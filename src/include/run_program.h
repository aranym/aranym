/*
 * run_program.h - run an Atari program given on the command line
 *
 * Copyright (c) 2026 ARAnyM developer team (see AUTHORS)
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

#ifndef RUN_PROGRAM_H
#define RUN_PROGRAM_H

#include <string>

/*
 * Prepare a floppy image for running a file: an Atari executable, a ZIP
 * archive, or a floppy image.
 *
 * 'video_mode' is the Falcon video mode to run it in.
 *
 * Returns the path of the image, which is 'filename' itself for a floppy
 * image, or a temporary file that is deleted when ARAnyM exits. Returns an
 * empty string and sets 'error' if it failed.
 */
std::string prepareProgramFloppy(const char *filename, unsigned video_mode, std::string &error);

#endif
