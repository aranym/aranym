/* SPDX-License-Identifier: GPL-2.0-or-later
 * Atari guest: sends and receives through the MIDI ACIA at $FFFC04 and
 * checks the 31250 baud timing against the 200 Hz system timer.
 *
 * Output: 1002 bytes (334 note-on messages) by polling.
 * Input:  after "MIDI-READY" the harness sends 3126 bytes, read by polling;
 *         after "MIDI-IRQ-READY" it sends 300 bytes, read by the receive
 *         interrupt (MFP GPIP 4, shared with the keyboard ACIA).
 */
#include <mint/osbind.h>
extern long nf_id(const char *);
extern long nf_call(long, ...);
extern void acia_irq_handler(void);
extern unsigned short ipl7(void);
extern void set_sr(unsigned short);
__asm__(".text\n_nf_id:\n.word 0x7300\nrts\n_nf_call:\n.word 0x7301\nrts\n");

#define IRQ_BYTES 300
volatile unsigned long irq_count, irq_calls, irq_errors;
volatile unsigned char irq_data[IRQ_BYTES];

#define MIDI_CONTROL (*(volatile unsigned char *)0xfffffc04UL)
#define MIDI_DATA (*(volatile unsigned char *)0xfffffc06UL)
#define MFP(offset) (*(volatile unsigned char *)(0xfffffa00UL + (offset)))
#define HZ200 (*(volatile unsigned long *)0x4baUL)
#define VECTOR(number) (*(volatile unsigned long *)((number) * 4UL))
#define ACIA_VECTOR 0x46
enum { RDRF = 0x01, TDRE = 0x02, FE = 0x10, OVRN = 0x20, IRQ = 0x80 };

static void text(const char *s) { nf_call(nf_id("NF_STDERR"), s); }
static void hex(const char *key, unsigned long value)
{
    char line[32];
    int i, n = 0;
    while (key[n]) { line[n] = key[n]; ++n; }
    for (i = 28; i >= 0; i -= 4) line[n++] = "0123456789abcdef"[(value >> i) & 15];
    line[n++] = '\r'; line[n++] = '\n'; line[n] = 0;
    text(line);
}

/* The data both sides expect: note-on messages, three bytes each. */
static unsigned char pattern(unsigned long i, unsigned seed)
{
    const unsigned long message = i / 3;
    switch (i % 3) {
    case 0: return 0x90 | (message & 15);
    case 1: return (message * seed + 5) & 0x7f;
    default: return (message * 7 + seed) & 0x7f;
    }
}

static void wait_tick(void)
{
    const unsigned long start = HZ200;
    while (HZ200 == start) ;
}

static long run(void)
{
    const unsigned char old_ierb = MFP(0x09), old_imrb = MFP(0x15);
    const unsigned long old_vector = VECTOR(ACIA_VECTOR);
    unsigned long i, start = 0, ticks, deadline;
    unsigned short sr;
    long error = 0;

    /* polling only: the ACIA line is masked in the MFP, Timer C keeps running */
    MFP(0x09) = old_ierb & ~0x40;
    MIDI_CONTROL = 0x03; /* master reset */
    MIDI_CONTROL = 0x15; /* /16 = 31250 baud, 8N1, no interrupts */
    while (MIDI_CONTROL & RDRF) (void)MIDI_DATA;

    /* output: 1001 byte times after the first byte reaches the shifter */
    wait_tick();
    for (i = 0; i < 1002; ++i) {
        deadline = HZ200 + 20;
        while (!(MIDI_CONTROL & TDRE))
            if ((long)(HZ200 - deadline) > 0) { error = 1; goto done; }
        if (i == 1) start = HZ200;
        MIDI_DATA = pattern(i, 3);
    }
    while (!(MIDI_CONTROL & TDRE)) ;
    ticks = HZ200 - start;
    hex("MIDI-OUT-TICKS ", ticks);
    if (ticks < 61 || ticks > 67) { error = 2; goto done; }

    /* input by polling: 3125 byte times between the first and the last byte */
    text("MIDI-READY\r\n");
    for (i = 0; i < 3126; ++i) {
        unsigned char status, value;
        deadline = HZ200 + (i ? 20 : 2000);
        while (!((status = MIDI_CONTROL) & RDRF))
            if ((long)(HZ200 - deadline) > 0) { hex("MIDI-IN-COUNT ", i); error = 3; goto done; }
        value = MIDI_DATA;
        if (status & (FE | OVRN)) { hex("MIDI-IN-STATUS ", status); error = 4; goto done; }
        if (value != pattern(i, 5)) { hex("MIDI-IN-INDEX ", i); error = 5; goto done; }
        if (i == 0) start = HZ200;
    }
    ticks = HZ200 - start;
    hex("MIDI-IN-TICKS ", ticks);
    if (ticks < 194 || ticks > 206) { error = 6; goto done; }

    /* input by interrupt */
    irq_count = irq_calls = irq_errors = 0;
    sr = ipl7();
    VECTOR(ACIA_VECTOR) = (unsigned long)acia_irq_handler;
    MIDI_CONTROL = 0x95; /* receive interrupt on */
    MFP(0x09) = old_ierb | 0x40;
    MFP(0x15) = old_imrb | 0x40;
    set_sr(sr);
    text("MIDI-IRQ-READY\r\n");
    deadline = HZ200 + 2000;
    while (irq_count < IRQ_BYTES && (long)(HZ200 - deadline) < 0) ;
    wait_tick();
    sr = ipl7();
    MFP(0x09) = old_ierb & ~0x40;
    set_sr(sr);
    hex("MIDI-IRQ-COUNT ", irq_count);
    hex("MIDI-IRQ-CALLS ", irq_calls);
    if (irq_count != IRQ_BYTES || irq_errors) { hex("MIDI-IRQ-ERRORS ", irq_errors); error = 7; goto done; }
    for (i = 0; i < IRQ_BYTES; ++i)
        if (irq_data[i] != pattern(i, 9)) { hex("MIDI-IRQ-INDEX ", i); error = 8; goto done; }
    if (MIDI_CONTROL & IRQ) { error = 9; goto done; }

done:
    sr = ipl7();
    MIDI_CONTROL = 0x03;
    MIDI_CONTROL = 0x95; /* as EmuTOS sets it */
    VECTOR(ACIA_VECTOR) = old_vector;
    MFP(0x15) = old_imrb;
    MFP(0x09) = old_ierb;
    set_sr(sr);
    hex("MIDI-RESULT ", error);
    text(error ? "MIDI GUEST FAIL\r\n" : "MIDI GUEST PASS\r\n");
    nf_call(nf_id("NF_EXIT"), error);
    return error;
}

int main(void)
{
    return (int)Supexec(run);
}
