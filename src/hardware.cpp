/*
 * hardware.cpp - Atari hardware emulation
 *
 * Copyright (c) 2001-2004 Petr Stehlik of ARAnyM dev team (see AUTHORS)
 * 
 * This file is part of the ARAnyM project which builds a new and powerful
 * TOS/FreeMiNT compatible virtual machine running on almost any hardware.
 *
 * ARAnyM is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * ARAnyM is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with ARAnyM; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */


#include "sysdeps.h"
#include "hardware.h"
#include "cpu_emulation.h"
#include "memory-uae.h"
#include "icio.h"
#include "acsifdc.h"
#include "rtc.h"
#include "blitter.h"
#include "ide.h"
#include "mmu.h"
#include "hostscreen.h"
#include "midi_file.h"
#include "midi_sequencer.h"
#include "videl.h"
#include "videl_zoom.h"
#include "joypads.h"
#include "scc.h"
#include "peripheral_clock.h"

#define DEBUG 0
#include "debug.h"

#define debug_print_IO(a) "unknown"

MFP *mfp;
MMU *mmu;
IKBD *ikbd;
MIDI *midi;
ACSIFDC *fdc;
RTC *rtc;
IDE *ide;
DSP *dsp;
BLITTER *blitter;
VIDEL *videl;
YAMAHA *yamaha;
ARADATA *aradata;
AUDIODMA *audiodma;
CROSSBAR *crossbar;
JOYPADS *joypads;
SCC *scc;

enum {iMFP = 0, iMMU, iIKBD, iMIDI, iFDC, iRTC, iIDE, iDSP, iBLITTER, iVIDEL,
	  iYAMAHA, iARADATA, iAUDIODMA, iCROSSBAR, iSCC, iCARTRIDGE, iJOYPADS,
	  /* the iITEMS must be the last one in the enum */
	  iITEMS};

BASE_IO *arhw[iITEMS];
/* The keyboard and MIDI ACIAs share the active-low interrupt line on GPIP 4. */
static bool acia_irq_sources[2] = {false, false};

void set_acia_irq(bool midi_source, bool asserted)
{
	const unsigned source = midi_source ? 1 : 0;
	if (acia_irq_sources[source] == asserted)
		return;
	acia_irq_sources[source] = asserted;
	if (mfp)
		mfp->setGPIPbit(0x10, acia_irq_sources[0] || acia_irq_sources[1] ? 0 : 0x10);
}

void HWInit()
{
	peripheral_clock_reset();
	acia_irq_sources[0] = acia_irq_sources[1] = false;
	arhw[iMFP] = mfp = new MFP(0xfffa00, 0x30);
	arhw[iMMU] = mmu = new MMU(0xff8000, 8);
	arhw[iIKBD] = ikbd = new IKBD(0xfffc00, 4);
#ifdef ENABLE_MIDI_SEQUENCER
	if (strcmp("sequencer", bx_options.midi.type)==0)
		midi = new MidiSequencer(0xfffc04, 4);
	else
#endif
		midi = new MidiFile(0xfffc04, 4);
	arhw[iMIDI] = midi;
	arhw[iFDC] = fdc = new ACSIFDC(0xff8600, 0x10);
	arhw[iRTC] = rtc = new RTC(0xff8960, 4);
	arhw[iIDE] = ide = new IDE(0xf00000, 0x3a);
	arhw[iDSP] = dsp = new DSP(0xffa200, 8);
	arhw[iBLITTER] = blitter = new BLITTER(0xff8A00, 0x3e);
	arhw[iVIDEL] = videl = new VidelZoom(0xff8200, 0xc4);
	arhw[iYAMAHA] = yamaha = new YAMAHA(0xff8800, 4);
	arhw[iARADATA] = aradata = new ARADATA(0xf90000, 18);
	arhw[iAUDIODMA] = audiodma = new AUDIODMA(0xff8900, 0x22);
	arhw[iCROSSBAR] = crossbar = new CROSSBAR(0xff8930, 0x14);
	arhw[iJOYPADS] = joypads = new JOYPADS(0xff9200, 0x24);

	arhw[iSCC] = scc = new SCC(0xff8c81, 8);
	arhw[iCARTRIDGE] = new BASE_IO(0xfa0000, 0x20000);
}
//	{"DMA/SCSI", 0xff8700, 0x16, &fake_io},
// 	{"SCSI", 0xff8780, 0x10, &fake_io},
//	{"MicroWire", 0xff8922, 0x4},
//	{"DMA/SCC", 0xff8C00, 0x16},
//	{"VME", 0xff8e00, 0x0c},
//	{"STFPC", 0xfffa40, 8},
//	{"RTC", 0xfffc20, 0x20}

void HWExit()
{
	for(int i=0; i<iITEMS; i++) {
		delete arhw[i];
	}
}

void HWReset()
{
	peripheral_clock_reset();
	acia_irq_sources[0] = acia_irq_sources[1] = false;
	for(int i=0; i<iITEMS; i++) {
		arhw[i]->reset();
	}
}

BASE_IO *getModule(memptr addr)
{
	for(int i=0; i<iITEMS; i++) {
		if (arhw[i]->isMyHWRegister(addr))
			return arhw[i];
	}
	D(bug("HW register %08x not emulated", addr));
	return NULL;
}

ARADATA* getARADATA(){ return aradata; /* (ARADATA*)arhw[ARADATA];*/ }
MFP* getMFP()		{ return mfp; }
MIDI* getMIDI()		{ return midi; }
YAMAHA* getYAMAHA()	{ return yamaha; }
VIDEL* getVIDEL()	{ return videl; }
DSP* getDSP()		{ return dsp; }
ACSIFDC *getFDC()	{ return fdc; }
IDE *getIDE()		{ return ide; }
AUDIODMA *getAUDIODMA()	{ return audiodma; }
CROSSBAR *getCROSSBAR()	{ return crossbar; }
JOYPADS *getJOYPADS()	{ return joypads; }
SCC* getSCC()	{ return scc; }

uae_u32 HWget_l (uaecptr addr) {
	D(bug("HWget_l %x <- %s at %08x", addr, debug_print_IO(addr), showPC()));
	BASE_IO *ptr = getModule(addr);
	if (ptr != NULL) {
		if (ptr != dsp) peripheral_clock_service();
		const auto value = ptr->handleReadL(addr);
		if (ptr == dsp) peripheral_clock_reschedule();
		else peripheral_clock_service();
		return value;
	}
	BUS_ERROR(addr);
}

uae_u16 HWget_w (uaecptr addr) {
	D(bug("HWget_w %x <- %s at %08x", addr, debug_print_IO(addr), showPC()));
	BASE_IO *ptr = getModule(addr);
	if (ptr != NULL) {
		if (ptr != dsp) peripheral_clock_service();
		const auto value = ptr->handleReadW(addr);
		if (ptr == dsp) peripheral_clock_reschedule();
		else peripheral_clock_service();
		return value;
	}
	BUS_ERROR(addr);
}

uae_u8 HWget_b (uaecptr addr) {
	D(bug("HWget_b %x <- %s at %08x", addr, debug_print_IO(addr), showPC()));
	BASE_IO *ptr = getModule(addr);
	if (ptr != NULL) {
		if (ptr != dsp) peripheral_clock_service();
		const auto value = ptr->handleRead(addr);
		if (ptr == dsp) peripheral_clock_reschedule();
		else peripheral_clock_service();
		return value;
	}
	BUS_ERROR(addr);
}

void HWput_l (uaecptr addr, uae_u32 value) {
	D(bug("HWput_l %x,%d ($%08x) -> %s at %08x", addr, value, value, debug_print_IO(addr), showPC()));
	BASE_IO *ptr = getModule(addr);
	if (ptr != NULL) {
		if (ptr != dsp) peripheral_clock_service();
		ptr->handleWriteL(addr, value);
		if (ptr == dsp) peripheral_clock_reschedule();
		else peripheral_clock_service();
		return;
	}
	BUS_ERROR(addr);
}

void HWput_w (uaecptr addr, uae_u16 value) {
	D(bug("HWput_w %x,%d ($%04x) -> %s at %08x", addr, value, value, debug_print_IO(addr), showPC()));
	BASE_IO *ptr = getModule(addr);
	if (ptr != NULL) {
		if (ptr != dsp) peripheral_clock_service();
		ptr->handleWriteW(addr, value);
		if (ptr == dsp) peripheral_clock_reschedule();
		else peripheral_clock_service();
		return;
	}
	BUS_ERROR(addr);
}

void HWput_b (uaecptr addr, uae_u8 value) {
	D(bug("HWput_b %x,%u ($%02x) -> %s at %08x", addr, value, value, debug_print_IO(addr), showPC()));
	BASE_IO *ptr = getModule(addr);
	if (ptr != NULL) {
		if (ptr != dsp) peripheral_clock_service();
		ptr->handleWrite(addr, value);
		if (ptr == dsp) peripheral_clock_reschedule();
		else peripheral_clock_service();
		return;
	}
	BUS_ERROR(addr);
}
