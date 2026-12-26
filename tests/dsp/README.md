# DSP, MFP timer and sound DMA tests

Two tests cover the Falcon DSP and the timing code it depends on.

## DSP core alone

`run.sh` builds `src/dsp_core.c`, `src/dsp_cpu.c` and `src/dsp_disasm.c`
with `jmp-decode.c` and runs the result on the host. It checks that
`JMP xxx` and `JSR xxx` are accepted with bits 12 to 15 of the opcode set:
MagiC 6.2 contains `JMP $108` encoded as `$0C5108`.

```sh
tests/dsp/run.sh /path/to/work
```

## Guest test

`fixtures/DSP.hex` is a TOS program built from `guest/dsp.c` and
`guest/dsp.S`. It runs in the emulator under EmuTOS and checks:

- **Bootstrap and polled host port.** The DSP is reset through PSG port A,
  a 512-word program is loaded through the host port, and six values are
  sent with polling. The DSP program returns the complement of each.
- **Host receive interrupt.** The same exchange with the receive interrupt
  enabled in the ICR and vector `$80` in the IVR. The handler must see the
  right values, vector offset `$200` in the exception frame and interrupt
  level 6, and must run exactly once per value.
- **MFP Timer A in delay mode.** Prescaler /200, data 123, counted over 200
  ticks of the 200 Hz system timer. The expected count is 100; 97 to 103 is
  accepted.
- **Sound DMA end-of-frame signal on Timer A.** A looped 8-bit mono frame
  of 6258 bytes at 12517 Hz is played for 400 ticks with Timer A in event
  count mode. The line is low while a frame plays, so with the falling edge
  selected in the AER the count is 5 (the start and four restarts), and
  with the rising edge it is 4 (the frame ends).
- **Guest time against host time.** The runner measures the host time
  between the two `DSP-TICK` lines that enclose 400 ticks. It must be
  between 1.8 and 2.4 seconds.

```sh
python3 tests/dsp/run.py \
  --emulator /path/to/aranym --firmware /path/to/emutos-aranym.img \
  --output /path/to/results
```

The guest is run with the JIT compiler off and then on. Give `--no-jit`
for an emulator built without a JIT compiler. `--output` receives the
guest's output for each run and `dsp-guest.json` with the results.

The emulator must be built with DSP emulation, which is the default. The
last check depends on the speed of the host and can fail on a heavily
loaded machine.

Rebuild the fixture with `build-fixtures.py --out-dir DIRECTORY`, which
needs `m68k-atari-mint-gcc`, and copy `DSP.hex` and `provenance.json` into
`fixtures/`. The compiler and the hashes of the guest and its sources are
recorded with the fixture.
