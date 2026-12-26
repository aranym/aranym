/* SPDX-License-Identifier: GPL-2.0-or-later
 * Atari guest: drives the Falcon DSP56001 through its host port at $FFFFA200
 * and checks MFP Timer A against the 200 Hz system timer.
 */
#include <mint/osbind.h>
extern long nf_id(const char *);
extern long nf_call(long, ...);
extern void dsp_irq_handler(void);
extern void timera_handler(void);
extern unsigned short ipl7(void);
extern void set_sr(unsigned short);
__asm__(".text\n_nf_id:\n.word 0x7300\nrts\n_nf_call:\n.word 0x7301\nrts\n");

volatile unsigned long dsp_irq_count, dsp_irq_value, dsp_irq_frame, dsp_irq_sr;
volatile unsigned long timera_count;
static unsigned char *dma_buffer; /* in ST-RAM: the sound DMA has 24 address bits */

#define HOST ((volatile unsigned char *)0xffffa200UL)
enum { ICR = 0, CVR = 1, ISR = 2, IVR = 3, TRXH = 5, TRXM = 6, TRXL = 7 };
#define PSG_SELECT (*(volatile unsigned char *)0xffff8800UL)
#define PSG_WRITE (*(volatile unsigned char *)0xffff8802UL)
#define MFP(offset) (*(volatile unsigned char *)(0xfffffa00UL + (offset)))
#define SOUND(offset) (*(volatile unsigned char *)(0xffff8900UL + (offset)))
#define HZ200 (*(volatile unsigned long *)0x4baUL)
#define VECTOR(number) (*(volatile unsigned long *)((number) * 4UL))
#define DSP_VECTOR 0x80
#define TIMERA_VECTOR 0x4d

/* P:$0040  wait for a word from the host, complement it, send it back */
static const unsigned long program[] = {
    0x0aa980, 0x000040, /* jclr #0,x:$ffe9,$40   HSR: HRDF */
    0x084c2b,           /* movep x:$ffeb,a1      HRX */
    0x200017,           /* not a */
    0x0aa981, 0x000044, /* jclr #1,x:$ffe9,$44   HSR: HTDE */
    0x08cc2b,           /* movep a1,x:$ffeb      HTX */
    0x0c0040,           /* jmp $40 */
};
static const unsigned long values[] = { 0x000001, 0x123456, 0x7fffff, 0x800000, 0xffffff, 0x000000 };

static void text(const char *s) { nf_call(nf_id("NF_STDERR"), s); }
static void hex(const char *key, unsigned long value)
{
    char out[11];
    unsigned i;
    for (i = 0; i < 8; ++i) out[i] = "0123456789abcdef"[(value >> (28 - 4 * i)) & 15];
    out[8] = '\r'; out[9] = '\n'; out[10] = 0;
    text(key); text(out);
}
static int wait_isr(unsigned char mask)
{
    const unsigned long start = HZ200;
    while (!(HOST[ISR] & mask))
        if (HZ200 - start > 400) return 0;
    return 1;
}
static void wait_ticks(unsigned long ticks)
{
    const unsigned long start = HZ200;
    while (HZ200 - start < ticks) ;
}
static int send(unsigned long word)
{
    if (!wait_isr(0x02)) return 0; /* TXDE */
    HOST[TRXH] = word >> 16; HOST[TRXM] = word >> 8; HOST[TRXL] = word;
    return 1;
}
static unsigned long receive(void)
{
    return ((unsigned long)HOST[TRXH] << 16) | ((unsigned long)HOST[TRXM] << 8) | HOST[TRXL];
}

static long run(void)
{
    unsigned long error = 0, old_vector, old_timera, count, before;
    unsigned char port_a, old_iera, old_imra, old_tacr, old_tadr;
    unsigned short sr;
    unsigned i;

    /* reset: PSG port A bit 4, then the bootstrap takes 512 words for P:$0000 */
    sr = ipl7();
    PSG_SELECT = 14; port_a = PSG_SELECT;
    PSG_SELECT = 14; PSG_WRITE = port_a | 0x10;
    PSG_SELECT = 14; PSG_WRITE = port_a & ~0x10;
    set_sr(sr);
    HOST[ICR] = 0;
    for (i = 0; i < 512; ++i) {
        unsigned long word = 0;
        if (i == 0) word = 0x0c0040; /* jmp $40 */
        else if (i >= 0x40 && i < 0x40 + sizeof(program) / sizeof(program[0])) word = program[i - 0x40];
        if (!send(word)) { error = 1; goto done; }
    }

    /* polled */
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        unsigned long reply;
        if (!send(values[i])) { error = 2; goto done; }
        if (!wait_isr(0x01)) { error = 3; goto done; } /* RXDF */
        reply = receive();
        hex("DSP-POLL ", reply);
        if (reply != (~values[i] & 0xffffffUL)) { error = 4; goto done; }
    }
    if (HOST[ISR] & 0x01) { error = 5; goto done; } /* reading emptied the register */

    /* receive interrupt: level 6, vector from IVR */
    old_vector = VECTOR(DSP_VECTOR);
    VECTOR(DSP_VECTOR) = (unsigned long)dsp_irq_handler;
    HOST[IVR] = DSP_VECTOR;
    dsp_irq_count = 0;
    HOST[ICR] = 0x01; /* RREQ */
    wait_ticks(4);
    if (dsp_irq_count) error = 6; /* nothing to receive yet */
    for (i = 0; !error && i < 3; ++i) {
        const unsigned long start = HZ200;
        if (!send(values[i + 1])) { error = 7; break; }
        while (dsp_irq_count != i + 1)
            if (HZ200 - start > 400) { error = 8; break; }
        if (error) break;
        hex("DSP-IRQ ", dsp_irq_value);
        if (dsp_irq_value != (~values[i + 1] & 0xffffffUL)) error = 9;
        else if ((dsp_irq_frame & 0xfff) != DSP_VECTOR * 4) error = 10;
        else if ((dsp_irq_sr & 0x0700) != 0x0600) error = 11;
    }
    wait_ticks(4);
    if (!error && dsp_irq_count != 3) error = 12; /* one interrupt for each word */
    HOST[ICR] = 0;
    HOST[IVR] = 0x0f;
    VECTOR(DSP_VECTOR) = old_vector;
    hex("DSP-IRQ-FRAME ", dsp_irq_frame);
    hex("DSP-IRQ-SR ", dsp_irq_sr);
    if (error) goto done;

    /* Timer A: 2457600 Hz / 200 / 123 = 99.9 Hz, counted over 200 ticks of the 200 Hz timer */
    sr = ipl7();
    old_iera = MFP(0x07); old_imra = MFP(0x13); old_tacr = MFP(0x19); old_tadr = MFP(0x1f);
    old_timera = VECTOR(TIMERA_VECTOR);
    VECTOR(TIMERA_VECTOR) = (unsigned long)timera_handler;
    MFP(0x19) = 0;
    MFP(0x1f) = 123;
    MFP(0x07) = old_iera | 0x20;
    MFP(0x13) = old_imra | 0x20;
    set_sr(sr);
    before = HZ200;
    while (HZ200 == before) ;
    timera_count = 0;
    MFP(0x19) = 7;
    wait_ticks(200);
    MFP(0x19) = 0;
    count = timera_count;
    sr = ipl7();
    MFP(0x07) = old_iera; MFP(0x13) = old_imra; MFP(0x1f) = old_tadr; MFP(0x19) = old_tacr;
    MFP(0x0b) = 0xdf; /* IPRA: drop a pending Timer A interrupt */
    VECTOR(TIMERA_VECTOR) = old_timera;
    set_sr(sr);
    hex("DSP-TIMERA ", count);
    if (count < 97 || count > 103) { error = 13; goto done; }

    /* sound DMA: a looped frame of 6258 bytes, 8 bit mono at 12517 Hz, ends
       every 0.5 s. The Falcon's sound line at the Timer A input is low while
       the DMA plays (see Hatari's crossbar.c): in 2 s Timer A counts 5 falling
       edges, at the start and at each restart, or 4 rising ones, at each end
       of the frame. */
    if (!dma_buffer) { error = 14; goto done; }
    for (i = 0; i < 6258; ++i) dma_buffer[i] = 0;
    for (i = 0; i < 2; ++i) {
        unsigned char old_aer;
        sr = ipl7();
        old_aer = MFP(0x03);
        old_iera = MFP(0x07); old_imra = MFP(0x13); old_tacr = MFP(0x19); old_tadr = MFP(0x1f);
        old_timera = VECTOR(TIMERA_VECTOR);
        VECTOR(TIMERA_VECTOR) = (unsigned long)timera_handler;
        MFP(0x19) = 0;
        MFP(0x03) = i ? (old_aer | 0x10) : (old_aer & ~0x10);
        MFP(0x1f) = 1;
        MFP(0x07) = old_iera | 0x20;
        MFP(0x13) = old_imra | 0x20;
        set_sr(sr);
        SOUND(0x01) = 0;
        SOUND(0x35) = 0; /* STE compatible sample rates */
        SOUND(0x21) = 0x81;
        before = (unsigned long)dma_buffer;
        SOUND(0x03) = before >> 16; SOUND(0x05) = before >> 8; SOUND(0x07) = before;
        before += 6258;
        SOUND(0x0f) = before >> 16; SOUND(0x11) = before >> 8; SOUND(0x13) = before;
        SOUND(0x00) = 0x04; /* Timer A input follows the playback */
        before = HZ200;
        while (HZ200 == before) ;
        timera_count = 0;
        MFP(0x19) = 8; /* event count */
        SOUND(0x01) = 0x03; /* play, loop */
        wait_ticks(410);
        count = timera_count;
        MFP(0x19) = 0;
        SOUND(0x01) = 0;
        sr = ipl7();
        SOUND(0x00) = 0;
        MFP(0x03) = old_aer;
        MFP(0x07) = old_iera; MFP(0x13) = old_imra; MFP(0x1f) = old_tadr; MFP(0x19) = old_tacr;
        MFP(0x0b) = 0xdf;
        VECTOR(TIMERA_VECTOR) = old_timera;
        set_sr(sr);
        hex(i ? "DSP-DMA-RISING " : "DSP-DMA-FALLING ", count);
        if (count != 5 - i) { error = 15 + i; goto done; }
    }

    /* the harness measures the host time between these two lines: 400 ticks are 2 s */
    before = HZ200;
    while (HZ200 == before) ;
    text("DSP-TICK BEGIN\r\n");
    wait_ticks(400);
    text("DSP-TICK END\r\n");

done:
    hex("DSP-RESULT ", error);
    text(error ? "DSP GUEST FAIL\r\n" : "DSP GUEST PASS\r\n");
    nf_call(nf_id("NF_EXIT"), error);
    return error;
}
int main(void)
{
    dma_buffer = (unsigned char *)Mxalloc(8192L, 0);
    return (int)Supexec(run);
}
