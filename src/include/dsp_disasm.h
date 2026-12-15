/*
	DSP M56001 emulation
	Disassembler

	(C) 2003-2008 ARAnyM developer team

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation; either version 2 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program; if not, see <https://www.gnu.org/licenses/>.
*/

/*
	This version of the file is taken from Hatari (src/falcon/dsp_disasm.h,
	commit 8a850e712ffa58342ab781010d88dbc11023de59), where the
	Hatari developers continued the work on this DSP emulation, and
	was then changed for ARAnyM. src/dsp-source.json records the hashes
	of the Hatari file and of this one.
*/

#ifndef DSP_DISASM_H
#define DSP_DISASM_H

#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	DSP_TRACE_MODE,
	DSP_DISASM_MODE
} dsp_trace_disasm_t;

/* Functions */
extern void dsp56k_disasm_init(void);
extern uint16_t dsp56k_disasm(dsp_trace_disasm_t value, FILE *fp);
extern const char* dsp56k_getInstructionText(void);

/* Registers change */
extern void dsp56k_disasm_reg_save(void);
extern void dsp56k_disasm_reg_compare(FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* DSP_DISASM_H */
