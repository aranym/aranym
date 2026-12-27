# WinUAE-derived 68040 core and x86-64 JIT

An optional CPU for x86-64 Linux hosts, built only with
`--enable-modern040-core`.
Without that option nothing here is compiled and ARAnyM's own interpreter,
MMU and x86 JIT are used as before.

It has two parts, both taken from [WinUAE](https://github.com/tonioni/WinUAE)
at commit `d82bc2549f27943d11dc59482d5388daf1c0f337`:

- **The 68040 core** (this directory). `integer.cpp` and `restart.cpp` are
  the 68040 instruction bodies of WinUAE's `cpuemu_31.cpp` with the helpers
  they need from `cpummu.cpp` and `newcpu_common.cpp`, extracted by the
  scripts in `tools/` (`modern040-extract.py`, `extract-modern040-restart.py`,
  `adapt-modern040-*.py`; `SOURCE.json` and `RESTART-SOURCE.json` record the
  inputs and hashes). `runtime/` wraps them in a small C interface
  (`runtime/c-api.h`) with the 68040 paged MMU and WinUAE's SoftFloat FPU.
  `aranym-adapter.cpp` connects that interface to ARAnyM's memory, hardware,
  interrupts, NatFeats and EmulOps.
- **The JIT** (`src/uae_cpu/compiler/modern040`), WinUAE's `jit/x86`: the
  64-bit clean x86-64 code generator with its pregenerated compiler tables
  (`upstream-compemu.cpp`, `upstream-compstbl.cpp`, `upstream-comptbl.h`),
  adapted to ARAnyM in `compemu_support.cpp`. `compemu_fpp.cpp` is ARAnyM's
  own x87 FPU compiler. `SOURCE.json` there lists the WinUAE file and hash
  of each one.

Translated code runs while the guest uses physical addresses. With the 68040
MMU enabled, when tracing and after a fault inside translated code the core
interprets, so paging, bus errors and their stack frames are those of the
WinUAE 68040. `--enable-fullmmu` is therefore not used with it.

## Building

The core is linked from a static library, which is built first. It needs a
checkout of WinUAE at the commit above for the SoftFloat sources, and a
compiler with C++20:

```
git clone https://github.com/tonioni/WinUAE.git
git -C WinUAE checkout d82bc2549f27943d11dc59482d5388daf1c0f337
python3 tools/build-modern040-library.py --upstream WinUAE --output /path/to/modern040
```

The output directory must be outside the ARAnyM source tree. Then:

```
./configure --enable-jit-compiler --enable-jit-fpu \
    --enable-modern040-core --with-modern040-library=/path/to/modern040/libmodern040.a
```

`--enable-jit-fpu` is optional. The executable is linked as a non-PIE.

## Settings

The usual `[JIT]` settings apply. `JITLazyFlush`, `JITInline` and
`JITUpdatePC` are fixed to `0`, `No` and `Yes`, the combination that is
tested.

`JITFPU` is off by default. With `JITFPU = Yes`, register moves, FADD, FSUB,
FMUL, FDIV, FSQRT, FABS, FNEG, FCMP and FTST in extended precision with
rounding to nearest are done in translated code, after a check of the
operands and FPCR; everything else is done by SoftFloat, and `tests/fpu-jit`
compares the two bit for bit. Not supported with `JITFPU = Yes`: enabled FPU
arithmetic exceptions (ARAnyM stops with a message when the guest takes
one), packed decimal operands.

## Tests

`tests/fpu-jit` and `tests/jit-hardware-probe` run Atari programs through
EmuTOS and need an x86-64 host; see their README files.

## Credits and licence

WinUAE is Copyright Toni Wilen and the WinUAE contributors, based on UAE,
Copyright Bernd Schmidt and others. The JIT is the UAE JIT compiler of
Bernd Meyer with the Basilisk II adaptation of Gwenole Beauchesne, as
maintained in WinUAE. The code is under the GNU General Public License
(`COPYING.WinUAE` is WinUAE's copy of it); the notices in the files are kept.
