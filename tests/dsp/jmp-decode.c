/* Runs the DSP56001 core alone and checks JMP/JSR xxx decoding.
 * MagiC 6.2 contains JMP $108 encoded as 0x0c5108 (bits 12-15 set), which
 * ARAnyM 1.1.0 ran and the Hatari-based core first rejected. Build with run.sh.
 */
#include <stdarg.h>
#include <stdio.h>
#include "dsp_core.h"
#include "dsp_cpu.h"
#include "dsp_host.h"

unsigned dsp_host_trace_mask = 0;
static int warnings;
void dsp_host_trace(unsigned mask, const char *format, ...) { (void)mask; (void)format; }
int dsp_host_trace_enabled(unsigned mask) { (void)mask; return 0; }
void dsp_host_warn(int level, const char *format, ...)
{
	va_list ap;
	(void)level;
	warnings++;
	va_start(ap, format);
	fprintf(stderr, "  warn: ");
	vfprintf(stderr, format, ap);
	va_end(ap);
}
int dsp_host_debug_enabled(void) { return 0; }
void dsp_host_debugger(void) {}
void dsp_host_ssi_receive_request(void) {}
void dsp_host_ssi_transmit_frame(uint32_t frame) { (void)frame; }
static void host_interrupt(int x) { (void)x; }

static int check(uint32_t inst, int is_jsr)
{
	dsp_core_reset();
	dsp_core.ramint[DSP_SPACE_P][0x51] = inst;
	dsp_core.pc = 0x51;
	const uint32_t sp_before = dsp_core.registers[DSP_REG_SP];
	warnings = 0;
	dsp56k_execute_instruction();
	const uint32_t sp_after = dsp_core.registers[DSP_REG_SP];
	const int pushed = sp_after != sp_before;
	const int ok = dsp_core.pc == (inst & 0xfff) && warnings == 0 && pushed == is_jsr;
	printf("%s %06x: pc=%04x (want %04x) warnings=%d stack %s\n", ok ? "PASS" : "FAIL",
	       inst, dsp_core.pc, inst & 0xfff, warnings, pushed ? "pushed" : "unchanged");
	return ok;
}

int main(void)
{
	static const struct { uint32_t inst; int jsr; } cases[] = {
		{ 0x0c0108, 0 }, /* JMP $108, canonical encoding */
		{ 0x0c5108, 0 }, /* the MagiC 6.2 word: bits 12-15 set */
		{ 0x0cf108, 0 },
		{ 0x0d0108, 1 }, /* JSR $108 */
	};
	int failed = 0;
	dsp_core_init(host_interrupt);
	for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
		failed += !check(cases[i].inst, cases[i].jsr);
	printf("%s\n", failed ? "FAILED" : "ALL PASS");
	return failed != 0;
}
