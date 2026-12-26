# x86-64 FPU JIT and CPU tests for the modern040 core

For builds with `--enable-modern040-core --enable-jit-fpu` (see
`src/modern040/README.md`), on a Linux x86-64 host:

```
python3 tests/fpu-jit/run.py --emulator PATH/aranym --firmware PATH/emutos-aranym.img --output RESULTS --cpu-regression
```

The Atari programs in `fixtures/` are booted through EmuTOS and report over
NatFeats. Each one runs twice, with `JITFPU = No` and `JITFPU = Yes`. In the
first run the FPU is WinUAE's SoftFloat (`ARANYM_FPU_SOFTFLOAT_REFERENCE=1`),
which is the reference; the second must give the same output word for word
and must report natively executed FPU instructions.

- `FPU` (`guest/probe.c`, `probe.S`): 192 combinations of arithmetic
  operations, FPCR modes and special values and 16 FMOVECR constants, each
  from cold and from translated code; the registers and FPSR of every case
  are compared. It also crosses an MMU permission boundary 128 times and
  checks FSAVE null/idle frames and FPSR bits written by the guest.
- `FPUCOMP` (`guest/compare.c`, `compare.S`): 768 FCMP cases, six operand
  pairs in four FPCR modes with every integer CCR, comparing FPSR, FPIAR,
  both registers and the CCR.
- `FPUTRAP` (`guest/traps.c`): enabled FPU arithmetic exceptions are not
  supported with the FPU JIT. The test expects ARAnyM to stop with its
  message for that case and exit status 3, not to continue wrongly.
- `--cpu-regression` adds the CPU programs of `tests/arm64-guest`: user,
  supervisor and master stacks, VBL and MFP interrupts on the master stack,
  self-modifying code and trace.
- `--benchmark` times one arithmetic loop (`FPUBENCH`, `guest/benchmark.c`)
  with ARAnyM's IEEE FPU core, SoftFloat and the FPU JIT, in 200 Hz ticks of
  the guest. `benchmark.py` times another loop (`GUARDBEN`,
  `guest/guard-benchmark.c`) on the host's clock. These are single loops,
  not a measure of the whole system.

The scripts check the hashes of the guest sources and programs against
`fixtures/*provenance.json`. `build-fixtures.py`, `build-compare.py` and
`build-guard-benchmark.py` rebuild the programs with an m68k-atari-mint
cross compiler:

```
python3 tests/fpu-jit/build-fixtures.py --output DIRECTORY
```

Copy the `.hex` files and the provenance file from there to `fixtures/`.
