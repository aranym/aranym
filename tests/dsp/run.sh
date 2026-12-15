#!/bin/sh
# Build the DSP core with tests/dsp/jmp-decode.c and run it.
# Usage: tests/dsp/run.sh [work directory, default build/dsp-test]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src
work=${1:-build/dsp-test}
mkdir -p "$work"
: > "$work/config.h"
${CC:-cc} -O1 -Wall -I"$work" -I"$src/include" "$src/dsp_core.c" "$src/dsp_cpu.c" \
	"$src/dsp_disasm.c" "$here/jmp-decode.c" -lm -o "$work/jmp-decode"
"$work/jmp-decode"
