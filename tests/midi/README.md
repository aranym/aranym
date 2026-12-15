# MIDI test

`fixtures/MIDI.hex` is a TOS program built from `guest/midi.c` and
`guest/midi.S`. It runs in the emulator under EmuTOS with MIDI input from
a named pipe and MIDI output to a file (`Type = file`, `Input`, `Output`),
and checks:

- **Output timing.** 1002 bytes (334 note-on messages) are sent by polling
  TDRE. At 31250 baud, 8N1, a byte takes 320 µs, so the 1001 bytes after
  the first take 64 ticks of the 200 Hz timer; 61 to 67 are accepted. The
  runner then compares the output file with the bytes sent, followed by the
  Note Off for every note on all 16 channels that the emulator sends when
  it closes the port.
- **Input timing.** After the guest prints `MIDI-READY` the runner writes
  3126 bytes into the pipe at once. The guest reads them by polling RDRF,
  checks each byte and that no framing or overrun error is reported, and
  expects 200 ticks between the first and the last byte (194 to 206).
- **Receive interrupt.** After `MIDI-IRQ-READY` the runner writes another
  300 bytes. The guest reads them in a handler on MFP GPIP 4, which the
  keyboard and MIDI ACIAs share, and expects every byte, no receive error,
  and the ACIA interrupt bit clear afterwards.

```sh
python3 tests/midi/run.py \
  --emulator /path/to/aranym --firmware /path/to/emutos-aranym.img \
  --output /path/to/results
```

The guest is run with the JIT compiler off and then on. Give `--no-jit`
for an emulator built without a JIT compiler. `--output` receives the
guest's output for each run and `midi-guest.json` with the results. The
runner needs a host with named pipes (Linux, macOS, BSD).

Rebuild the fixture with `build-fixtures.py --out-dir DIRECTORY`, which
needs `m68k-atari-mint-gcc`, and copy `MIDI.hex` and `provenance.json` into
`fixtures/`. The compiler and the hashes of the guest and its sources are
recorded with the fixture.
