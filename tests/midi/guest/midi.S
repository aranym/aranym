/* SPDX-License-Identifier: GPL-2.0-or-later */
.text
.even
.globl _acia_irq_handler,_ipl7,_set_sr

/* MFP GPIP 4: keyboard and MIDI ACIA. Store MIDI bytes, drop keyboard bytes,
   flag receive errors, end of interrupt in ISRB. */
_acia_irq_handler:
    movem.l %d0-%d1/%a0,-(%sp)
    addq.l  #1,_irq_calls
1:  move.b  0xfffffc04,%d0
    btst    #0,%d0
    beq.s   2f
    move.b  0xfffffc06,%d1
    andi.b  #0x30,%d0
    beq.s   3f
    addq.l  #1,_irq_errors
3:  move.l  _irq_count,%d0
    cmpi.l  #300,%d0
    bcc.s   1b
    lea     _irq_data,%a0
    move.b  %d1,0(%a0,%d0.l)
    addq.l  #1,_irq_count
    bra.s   1b
2:  btst    #0,0xfffffc00
    beq.s   4f
    move.b  0xfffffc02,%d0
    bra.s   2b
4:  move.b  #0xbf,0xfffffa11
    movem.l (%sp)+,%d0-%d1/%a0
    rte

_ipl7:
    move.w  %sr,%d0
    ori.w   #0x0700,%sr
    rts

_set_sr:
    move.w  6(%sp),%sr
    rts
