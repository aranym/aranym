# AArch64 FPU JIT tests

With `--enable-jit-fpu`, the AArch64 JIT compiles FPU register operations
natively: moves, FSQRT, FABS, FNEG, FADD, FSUB, FMUL, FDIV, FCMP and FTST,
including the 68040 single and double precision forms. It works on ARAnyM's
own FPU registers. Each operation checks its operands and the FPU control
register first; non-finite or out of range operands, rounding modes other
than the default and enabled exceptions go to the interpreter, as does every
other FPU instruction. Precision is that of the IEEE FPU core, as before.

The FPU JIT is off by default. Enable it in the config:

```ini
[JIT]
JIT = Yes
JITFPU = Yes
```

`run.py` runs the same test program with the interpreter, the integer JIT
and the FPU JIT, and compares all 266 result profiles (FPCR, special and
extreme values, constant ROM, guard boundaries, signed zero, division and
square root): every result, register, status word and CCR must match the
interpreter. With `ARANYM_ARM_FPU_DIAGNOSTICS=1` the FPU JIT run must report
natively executed FPU operations.

```
python3 tests/arm-fpu/run.py --emulator src/aranym --firmware PATH/emutos-aranym.img --output RESULTS
```

`--benchmark` adds a timed ten-million-iteration FPU loop.
