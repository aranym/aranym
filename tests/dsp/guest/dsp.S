/* SPDX-License-Identifier: GPL-2.0-or-later */
.text
.even
.globl _dsp_irq_handler,_timera_handler,_ipl7,_set_sr

/* DSP host receive interrupt: note SR and the frame, read the word (this ends the request) */
_dsp_irq_handler:
    move.l  %d0,-(%sp)
    moveq   #0,%d0
    move.w  %sr,%d0
    move.l  %d0,_dsp_irq_sr
    moveq   #0,%d0
    move.w  10(%sp),%d0
    move.l  %d0,_dsp_irq_frame
    moveq   #0,%d0
    move.b  0xffffa205,%d0
    lsl.l   #8,%d0
    move.b  0xffffa206,%d0
    lsl.l   #8,%d0
    move.b  0xffffa207,%d0
    move.l  %d0,_dsp_irq_value
    addq.l  #1,_dsp_irq_count
    move.l  (%sp)+,%d0
    rte

/* MFP Timer A: count, end of interrupt in ISRA */
_timera_handler:
    addq.l  #1,_timera_count
    move.b  #0xdf,0xfffffa0f
    rte

_ipl7:
    move.w  %sr,%d0
    ori.w   #0x0700,%sr
    rts

_set_sr:
    move.w  6(%sp),%sr
    rts
