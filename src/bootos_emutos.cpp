/*
	ROM / OS loader, EmuTOS

	ARAnyM (C) 2005-2006 Patrice Mandin

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation; either version 2 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program; if not, write to the Free Software
	Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

#include "sysdeps.h"
#include "cpu_emulation.h"
#include "bootos_emutos.h"
#include "aranym_exception.h"

#define DEBUG 0
#include "debug.h"

/*
 * new extended os header for EmuTOS,
 * available since 2019/10/31
 * magic changed from 'OSEX' to 'OSXH' on 2020/07/21
 */
typedef struct
{
	uint32_t magic;           /* magic value 'OSXH' */
	uint32_t size;            /* size of this structure */
	uint32_t version;         /* version number, e.g. 0x00090c00 for 0.9.12 */
	uint32_t version_offset;  /* offset to version string */
    uint32_t feature_flags;   /* feature flags */
#define OSXH_LINEA 0x00000001
    uint16_t machine_flags;   /* supported machines */
    uint16_t processor_flags; /* supported processors */
    uint8_t bootdelay;        /* cold-boot delay */
    uint8_t __pad;
} OSXH_HEADER;

/*	EmuTOS ROM class */

EmutosBootOs::EmutosBootOs(void) ARANYM_THROWS(AranymException)
{
	emutos_load(true);
}

/*--- Private functions ---*/

void EmutosBootOs::emutos_load(bool cold) ARANYM_THROWS(AranymException)
{
	int osxh_header;
	uint32_t feature_flags = 0;

	if (strlen(bx_options.tos.emutos_path) == 0)
		throw AranymException("Path to EmuTOS ROM image file undefined");

	load(bx_options.tos.emutos_path);

	init(cold);

	infoprint("EmuTOS %02x%02x/%02x/%02x loading from '%s'... [OK]",
		ROMBaseHost[0x1a], ROMBaseHost[0x1b],
		ROMBaseHost[0x18], ROMBaseHost[0x19],
		bx_options.tos.emutos_path
	);
	if (ROMBaseHost[0x2c] != 'E' ||
		ROMBaseHost[0x2d] != 'T' ||
		ROMBaseHost[0x2e] != 'O' ||
		ROMBaseHost[0x2f] != 'S')
	{
		bug("warning: %s does not seem to be EmuTOS image", bx_options.tos.emutos_path);
	}

	osxh_header = -1;
	for (int ptr = 0; ptr < 0x4000; ptr += 2)
	{
		if (ROMBaseHost[ptr +  0] == 'O' &&
			ROMBaseHost[ptr +  1] == 'S' &&
			ROMBaseHost[ptr +  2] == 'X' &&
			ROMBaseHost[ptr +  3] == 'H')
		{
			osxh_header = ptr;
			break;
		}
	}

	if (osxh_header >= 0)
	{
		uint32_t headersize = do_get_mem_long((uae_u32 *)(ROMBaseHost + osxh_header + 4));
		D(bug("OSXH header (%u) found at 0x%08x", headersize, osxh_header));
		if (headersize >= 20)
		{
			uint32_t version_offset = do_get_mem_long((uae_u32 *)(ROMBaseHost + osxh_header + 12));
			const char *version_string = ROMBaseHost[osxh_header + 11] != 0 && version_offset ? (const char *)ROMBaseHost + version_offset : "";

			feature_flags = do_get_mem_long((uae_u32 *)(ROMBaseHost + osxh_header + 16));
			if (ROMBaseHost[osxh_header + 11] != 0)
				infoprint("EmuTOS version %u.%u.%u.%u+ %s",
					ROMBaseHost[osxh_header + 8],
					ROMBaseHost[osxh_header + 9],
					ROMBaseHost[osxh_header + 10],
					ROMBaseHost[osxh_header + 11],
					version_string);
			else if (ROMBaseHost[osxh_header + 10] != 0)
				infoprint("EmuTOS version %u.%u.%u %s",
					ROMBaseHost[osxh_header + 8],
					ROMBaseHost[osxh_header + 9],
					ROMBaseHost[osxh_header + 10],
					version_string);
			else
				infoprint("EmuTOS version %u.%u %s",
					ROMBaseHost[osxh_header + 8],
					ROMBaseHost[osxh_header + 9],
					version_string);
		}
	}

	if (!(feature_flags & OSXH_LINEA))
	{
		/*
		 * Only EmuTOS versions with this flag tell us the address of their
		 * Line-A variables, see NFCONFIG_LINEA in nf_config.cpp
		 */
		infoprint("Warning: this EmuTOS is too old to report the mouse position to ARAnyM, please update it");
	}
}
