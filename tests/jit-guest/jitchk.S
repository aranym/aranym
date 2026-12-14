| SPDX-License-Identifier: GPL-2.0-or-later
|
| JIT regression guests: run each with JIT = No and JIT = Yes, the results
| must be the same and as expected. Assembled once per test with
| --defsym TEST=n (see build.py), position independent, no relocations.
|
|   TEST=1 cachestate: the JIT control EmulOp reports the I-cache state
|          (bit 3) after a MOVEC to CACR.
|   TEST=2 rtetrace:   RTE with T1 set into an already translated block
|          traces exactly the first instruction of that block.
|   TEST=3 stop:       STOP followed by an already translated block lets
|          the interrupt in before the instruction after STOP runs.
|   TEST=4 jitfpu:     the same FPU code gives the same result before and
|          after JITFPU is switched off and on again with the JIT control
|          EmulOp (run with JITFPU = Yes).
|
| Output lines start with "JITCHK", the last one is "JITCHK <name> PASS"
| or "JITCHK <name> FAIL", and NF_EXIT returns the failure code (0: pass).

	.text
start:
	clr.l	-(%sp)			| GEMDOS Super(0): stay in supervisor mode
	move.w	#0x20,-(%sp)
	trap	#1
	addq.l	#6,%sp
	move.w	#0x2700,%sr
	lea	name_stderr(%pc),%a0
	bsr	nfid
	lea	id_stderr(%pc),%a1
	move.l	%d0,(%a1)
	lea	name_exit(%pc),%a0
	bsr	nfid
	lea	id_exit(%pc),%a1
	move.l	%d0,(%a1)
	moveq	#0,%d7			| result: 0 = pass, else the failed check

.if TEST == 1
	bsr	test_cachestate
	lea	msg_name1(%pc),%a0
.endif
.if TEST == 2
	bsr	test_rtetrace
	lea	msg_name2(%pc),%a0
.endif
.if TEST == 3
	bsr	test_stop
	lea	msg_name3(%pc),%a0
.endif
.if TEST == 4
	bsr	test_jitfpu
	lea	msg_name4(%pc),%a0
.endif

	bsr	print			| "JITCHK <name> "
	lea	msg_pass(%pc),%a0
	tst.l	%d7
	beq.s	1f
	lea	msg_fail(%pc),%a0
1:	bsr	print
	move.l	%d7,-(%sp)		| NF_EXIT(result)
	move.l	id_exit(%pc),-(%sp)
	bsr	nfcall_op
2:	bra.s	2b

|----------------------------------------------------------------------
| TEST 1: I-cache state reported by the JIT control EmulOp

test_cachestate:
	movec	%cacr,%d6		| keep the current CACR
	move.l	#0x80008000,%d0		| instruction and data cache on
	movec	%d0,%cacr
	moveq	#-1,%d0			| d0 = -1: query only
	.word	0x713b			| M68K_EMUL_OP_JIT
	move.l	%d0,%d5
	moveq	#0,%d0			| both caches off
	movec	%d0,%cacr
	moveq	#-1,%d0
	.word	0x713b
	move.l	%d0,%d4
	movec	%d6,%cacr		| restore
	lsr.l	#3,%d5			| keep bit 3 only: bit 0 says whether
	andi.l	#1,%d5			| the JIT is on, which differs per run
	lsr.l	#3,%d4
	andi.l	#1,%d4

	lea	lbl_state_on(%pc),%a0
	move.l	%d5,%d0
	bsr	printhex
	lea	lbl_state_off(%pc),%a0
	move.l	%d4,%d0
	bsr	printhex
	tst.l	%d5			| cache on: bit 3 set
	bne.s	1f
	moveq	#1,%d7
	rts
1:	tst.l	%d4			| cache off: bit 3 clear
	beq.s	2f
	moveq	#2,%d7
2:	rts

|----------------------------------------------------------------------
| TEST 2: RTE with T1 into a translated block

test_rtetrace:
	movec	%vbr,%a1
	lea	0x24(%a1),%a1		| trace vector
	move.l	(%a1),%d6
	lea	trace_handler(%pc),%a0
	move.l	%a0,(%a1)
	lea	trace_count(%pc),%a2
	clr.l	(%a2)

	move.w	#511,%d5		| make both blocks hot, no trace
1:	move.w	#0x2700,%d0
	bsr	rte_cycle
	dbra	%d5,1b
	move.l	(%a2),%d4		| traces during warm-up: must be 0

	clr.l	(%a2)
	lea	trace_pc(%pc),%a0
	clr.l	(%a0)
	move.w	#0xa700,%d0		| T1, S, IPL 7
	bsr	rte_cycle
	move.l	%d6,(%a1)		| restore the trace vector

	lea	lbl_warm(%pc),%a0
	move.l	%d4,%d0
	bsr	printhex
	lea	lbl_count(%pc),%a0
	move.l	(%a2),%d0
	bsr	printhex
	lea	lbl_pc_off(%pc),%a0	| stacked PC relative to rte_next
	move.l	trace_pc(%pc),%d0
	lea	rte_next(%pc),%a3
	sub.l	%a3,%d0
	bsr	printhex
	move.l	%d0,%d3

	tst.l	%d4
	beq.s	2f
	moveq	#1,%d7
	rts
2:	cmpi.l	#1,(%a2)		| exactly one trace exception
	beq.s	3f
	moveq	#2,%d7
	rts
3:	tst.l	%d3			| after the first instruction
	beq.s	4f
	moveq	#3,%d7
4:	rts

| d0.w = SR to return with. RTE ends the block (and is interpreted),
| rte_target starts the next one.
rte_cycle:
	lea	rte_target(%pc),%a0
	clr.w	-(%sp)			| format 0
	move.l	%a0,-(%sp)		| PC
	move.w	%d0,-(%sp)		| SR
	rte
rte_target:
	moveq	#1,%d3			| the instruction to be traced
rte_next:
	move.w	#0x2700,%sr
	rts

trace_handler:
	move.l	%a0,-(%sp)
	lea	trace_count(%pc),%a0
	addq.l	#1,(%a0)
	lea	trace_pc(%pc),%a0
	move.l	6(%sp),(%a0)		| stacked PC
	andi.w	#0x3fff,4(%sp)		| clear T1/T0 in the stacked SR
	move.l	(%sp)+,%a0
	rte

|----------------------------------------------------------------------
| TEST 3: STOP followed by a translated block

test_stop:
	movec	%vbr,%a1
	move.l	0x70(%a1),%d6		| VBL (level 4 autovector)
	lea	irq_handler(%pc),%a0
	move.l	%a0,0x70(%a1)
	move.b	0xfffffa13,%d4		| MFP IMRA/IMRB: mask the MFP so that
	move.b	0xfffffa15,%d3		| only the VBL ends the STOP
	clr.b	0xfffffa13
	clr.b	0xfffffa15
	lea	irq_count(%pc),%a2
	clr.l	(%a2)
	lea	irq_late(%pc),%a3
	clr.l	(%a3)

	moveq	#63,%d5
1:	bsr	stop_cycle
	dbra	%d5,1b

	move.b	%d4,0xfffffa13		| restore
	move.b	%d3,0xfffffa15
	move.l	%d6,0x70(%a1)

	lea	lbl_irqs(%pc),%a0
	move.l	(%a2),%d0
	bsr	printhex
	lea	lbl_late(%pc),%a0
	move.l	(%a3),%d0
	bsr	printhex

	tst.l	(%a3)			| the handler never ran late
	beq.s	2f
	moveq	#1,%d7
	rts
2:	cmpi.l	#64,(%a2)		| one interrupt per STOP
	bcc.s	3f
	moveq	#2,%d7
3:	rts

| STOP ends the block (and is interpreted), stop_next starts the next one.
stop_cycle:
	lea	stop_flag(%pc),%a0
	clr.w	(%a0)
	stop	#0x2300
stop_next:
	move.w	#1,(%a0)		| must run after the interrupt handler
	move.w	#0x2700,%sr
	rts

irq_handler:
	move.l	%a0,-(%sp)
	lea	irq_count(%pc),%a0
	addq.l	#1,(%a0)
	lea	stop_flag(%pc),%a0
	tst.w	(%a0)
	beq.s	1f
	lea	irq_late(%pc),%a0	| stop_next already ran
	addq.l	#1,(%a0)
1:	move.l	(%sp)+,%a0
	rte

|----------------------------------------------------------------------
| TEST 4: FPU code across a JITFPU off/on switch

test_jitfpu:
	bsr	fpu_phase		| JITFPU as configured (on)
	move.l	%d0,%d4
	move.l	%d1,%d3			| d3: calls that gave another result
	moveq	#0,%d1
	bsr	set_jitfpu		| off
	move.l	%d0,%d6
	bsr	fpu_phase
	move.l	%d0,%d5
	add.l	%d1,%d3
	moveq	#1,%d1
	bsr	set_jitfpu		| on again
	move.l	%d0,%d2
	bsr	fpu_phase
	add.l	%d1,%d3
	lea	fres_on2(%pc),%a0
	move.l	%d0,(%a0)

	lea	lbl_fpu_on(%pc),%a0
	move.l	%d4,%d0
	bsr	printhex
	lea	lbl_fpu_off(%pc),%a0
	move.l	%d5,%d0
	bsr	printhex
	lea	lbl_fpu_on2(%pc),%a0
	move.l	fres_on2(%pc),%d0
	bsr	printhex
	lea	lbl_fpu_mis(%pc),%a0
	move.l	%d3,%d0
	bsr	printhex
	lea	lbl_fpu_boff(%pc),%a0
	move.l	%d6,%d0
	bsr	printhex
	lea	lbl_fpu_bon(%pc),%a0
	move.l	%d2,%d0
	bsr	printhex

	tst.l	%d3			| every call gave its phase's result
	beq.s	1f
	moveq	#1,%d7
	rts
1:	cmp.l	%d4,%d5			| and the phases agree
	bne.s	2f
	cmp.l	fres_on2(%pc),%d4
	beq.s	3f
2:	moveq	#2,%d7
	rts
3:	tst.l	%d6			| the EmulOp reports JITFPU off
	beq.s	4f
	moveq	#3,%d7
4:	rts

| d1 = 0 or 1: set JITFPU, keep the other JIT control bits as they are.
| -> d0 = JITFPU bit as reported afterwards
set_jitfpu:
	moveq	#-1,%d0
	.word	0x713b			| query
	andi.l	#0xfffffffd,%d0
	add.l	%d1,%d1
	or.l	%d1,%d0
	.word	0x713b			| set
	moveq	#-1,%d0
	.word	0x713b
	lsr.l	#1,%d0
	andi.l	#1,%d0
	rts

| 64 calls of fpu_calc -> d0 = result of the first, d1 = calls that differ
fpu_phase:
	movem.l	%d2-%d6,-(%sp)
	bsr	fpu_calc
	move.l	%d0,%d4
	moveq	#0,%d6
	moveq	#63,%d5
1:	bsr	fpu_calc
	cmp.l	%d4,%d0
	beq.s	2f
	addq.l	#1,%d6
2:	dbra	%d5,1b
	move.l	%d4,%d0
	move.l	%d6,%d1
	movem.l	(%sp)+,%d2-%d6
	rts

| Register to register operations, which the AArch64 FPU JIT translates,
| on values that are exact in double precision, plus sqrt(2)^2, which
| is not. -> d0 = sum of the results' bits
fpu_calc:
	lea	fbuf(%pc),%a0
	moveq	#0,%d0
	fmove.l	#7,%fp0
	fmove.l	#4,%fp1
	fdiv.x	%fp1,%fp0		| 1.75
	fmove.l	#12,%fp2
	fmul.x	%fp2,%fp0		| 21
	fmove.x	%fp0,%fp3
	fmul.x	%fp3,%fp3		| 441
	fsqrt.x	%fp3,%fp4		| 21
	fsub.x	%fp4,%fp0		| 0
	fadd.x	%fp3,%fp0		| 441
	fmove.l	#3,%fp5
	fdiv.x	%fp5,%fp0		| 147
	fmove.l	#2,%fp6
	fsqrt.x	%fp6,%fp6
	fmul.x	%fp6,%fp6		| 2.0000000000000004
	fcmp.x	%fp4,%fp0		| 147 > 21
	fbgt	1f
	addi.l	#0x10000,%d0
1:	fmove.d	%fp0,(%a0)
	add.l	(%a0),%d0
	add.l	4(%a0),%d0
	fmove.d	%fp4,(%a0)
	add.l	(%a0),%d0
	fmove.d	%fp6,(%a0)
	add.l	(%a0),%d0
	add.l	4(%a0),%d0
	rts

|----------------------------------------------------------------------
| NatFeats and output

nfid:					| a0 = name -> d0 = id
	move.l	%a0,-(%sp)
	bsr	nfid_op
	addq.l	#4,%sp
	rts
nfid_op:
	.word	0x7300			| NATFEAT_ID
	rts
nfcall_op:
	.word	0x7301			| NATFEAT_CALL
	rts

print:					| a0 = string
	movem.l	%d0-%d2/%a0-%a2,-(%sp)
	move.l	%a0,-(%sp)
	move.l	id_stderr(%pc),-(%sp)
	bsr	nfcall_op
	addq.l	#8,%sp
	movem.l	(%sp)+,%d0-%d2/%a0-%a2
	rts

printhex:				| a0 = label, d0 = value
	movem.l	%d0-%d2/%a0-%a1,-(%sp)
	bsr	print
	lea	hexbuf(%pc),%a1
	lea	hexdigits(%pc),%a0
	moveq	#7,%d2
1:	rol.l	#4,%d0
	move.l	%d0,%d1
	andi.w	#15,%d1
	move.b	(%a0,%d1.w),(%a1)+
	dbra	%d2,1b
	lea	hexbuf(%pc),%a0
	bsr	print
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
	rts

|----------------------------------------------------------------------
| Data (in the text segment, so that the program needs no relocation)

	.balign	4
id_stderr:	.long	0
id_exit:	.long	0
trace_count:	.long	0
trace_pc:	.long	0
irq_count:	.long	0
irq_late:	.long	0
stop_flag:	.word	0
	.balign	4
fres_on2:	.long	0
fbuf:		.long	0,0
hexbuf:		.ascii	"00000000\r\n\0"
hexdigits:	.ascii	"0123456789abcdef"
name_stderr:	.asciz	"NF_STDERR"
name_exit:	.asciz	"NF_EXIT"
msg_name1:	.asciz	"JITCHK cachestate "
msg_name2:	.asciz	"JITCHK rtetrace "
msg_name3:	.asciz	"JITCHK stop "
msg_name4:	.asciz	"JITCHK jitfpu "
msg_pass:	.asciz	"PASS\r\n"
msg_fail:	.asciz	"FAIL\r\n"
lbl_state_on:	.asciz	"JITCHK cachestate cache-bit-when-on="
lbl_state_off:	.asciz	"JITCHK cachestate cache-bit-when-off="
lbl_warm:	.asciz	"JITCHK rtetrace warmup-traces="
lbl_count:	.asciz	"JITCHK rtetrace traces="
lbl_pc_off:	.asciz	"JITCHK rtetrace pc-minus-expected="
lbl_irqs:	.asciz	"JITCHK stop interrupts="
lbl_late:	.asciz	"JITCHK stop late-interrupts="
lbl_fpu_on:	.asciz	"JITCHK jitfpu result-on="
lbl_fpu_off:	.asciz	"JITCHK jitfpu result-off="
lbl_fpu_on2:	.asciz	"JITCHK jitfpu result-on-again="
lbl_fpu_mis:	.asciz	"JITCHK jitfpu mismatches="
lbl_fpu_boff:	.asciz	"JITCHK jitfpu jitfpu-bit-after-off="
lbl_fpu_bon:	.asciz	"JITCHK jitfpu jitfpu-bit-after-on="
	.balign	2
