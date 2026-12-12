# AArch64 JIT guest tests

Runs small Atari test programs with the JIT disabled and enabled. Each
program checks registers, CCR, NatFeat calls, user/supervisor/master stacks,
VBL and MFP interrupt frames with RTE, self-modifying code with CPUSHA, and
trace recovery in hot blocks, and prints a PASS or FAIL marker. With the JIT
enabled the emulator must also report translated guest instructions
(`ARANYM_ARM64_JIT_DIAGNOSTICS=1`); a run that only fell back to the
interpreter fails. A program with a deliberately wrong expectation must fail.

On Linux AArch64, after building with
`--enable-jit-compiler --enable-jit-fpu` (the AArch64 JIT is on by default there):

```
python3 tests/arm64-guest/run.py --fpu-jit --emulator src/aranym --firmware PATH/emutos-aranym.img --output RESULTS
```

Leave out `--fpu-jit` for a build without `--enable-jit-fpu`.

The programs are checked in as `fixtures/*.hex`. `fixtures/provenance.json`
records the SHA-256 of each program and of its sources in `guest/`; rebuild
them with `build-fixtures.py` and an m68k-atari-mint cross compiler.
