[![Build](https://github.com/aranym/aranym/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/aranym/aranym/actions/workflows/build.yml)

Latest snapshot: [development snapshot](https://github.com/aranym/aranym/releases/tag/snapshot) (built from every commit to master)
Latest release: [latest release](https://github.com/aranym/aranym/releases/latest)

<a alt="Get it from the Snap Store" href="https://snapcraft.io/aranym"><img alt="Get it from the Snap Store" src="https://snapcraft.io/static/images/badges/en/snap-store-black.svg" width="100"></a>

      ARAnyM (Atari Running on Any Machine)
      version 2.3.0 released on 2026/12/26


# What is this?

ARAnyM is a multiplatform virtual machine (a software layer, or an emulator)
for running Atari ST/TT/Falcon operating systems and applications on almost
any hardware with many host operating systems.
The reason for writing ARAnyM is to provide Atari power users with
faster and better machines. The ultimate goal is to create a new platform
where TOS/GEM applications could continue to live forever.

# Features:

   - 68040 CPU, optionally with full MMU emulation (aranym-mmu), or with
     a JIT compiler to native x86, x86-64 or ARM code (aranym-jit)
   - 68040 and 68881/2 FPU
   - 14 MB ST-RAM and up to 3824 MB (configurable) of FastRAM
   - VIDEL, Blitter, MFP, SCC, ACIA, IKBD and the DSP56001 for highest
     possible compatibility
   - Sound (compatible with Atari Falcon DMA Sound)
   - Atari floppy DD/HD for connecting floppy image or real floppy drive
   - two IDE channels for connecting disk images, harddrives or CD-ROMs
   - extended keyboard and mouse support (including mouse wheel), with
     the mouse moving freely in and out of the window
   - host joysticks and gamepads as Atari joysticks and Jaguar joypads
   - MIDI, parallel and serial ports connected to host files, programs
     or devices
   - direct access to host file system via BetaDOS and MiNT xfs drivers
   - networking using ethernet emulation with a driver for MiNT-Net:
     user-mode networking (SLIRP) that works without any setup or root
     rights, with host ports forwarded to the Atari on request, or a TAP
     device on the host for a routed or bridged network
   - TOS 4.04, EmuTOS, MagiC or Linux-m68k as the boot operating system;
     EmuTOS is downloaded automatically if no operating system is found
   - runs with FreeMiNT, MagiC, and any other operating system that runs
     also on real Atari computer.
   - NatFeat drivers for fast host-accelerated graphics in any resolution
     (fVDI, optionally via OpenGL), sound (zmagxsnd), OpenGL for Atari
     programs (nfosmesa), a clipboard shared with the host, JPEG decoding
     and host SCSI devices
   - Native CD-ROM access (under Linux, other OS: audio CD only), without
     scsi/ide/whatsoever emulation
   - USB and PCI NatFeat support for developing Atari drivers on ARAnyM
   - runs on Linux, Windows, macOS and other systems with SDL2
   - a built-in MCP server, so an AI agent can drive the machine: screen,
     keyboard, mouse, serial, floppy and a 68040 debugger
     (see [doc/MCP.md](doc/MCP.md))

Any help with programming, documentation or porting is very welcome!


# Installing

See [INSTALL](INSTALL) file and https://github.com/aranym/aranym/wiki

You can also visit https://repology.org/metapackage/aranym/versions to check
whether your distribution has a pre-compiled version already.


# Configuring and running

See https://github.com/aranym/aranym/wiki


# Keyboard shortcuts

### Keys not found on a PC keyboard:

- Atari Help key - mapped on the F11
- Atari Undo key - mapped on the F12

### Keys not found on Atari keyboard:

- Page Up key    - mapped as Shift+Arrow Up (usual combination in GEM apps)
- Page Down key  - mapped as Shift+Arrow Down (usual combo in GEM apps)

### Special keys (most can be re-defined in the SETUP):

- Pause/Break    - invoke SETUP GUI (ARAnyM on-the-fly configuration)
- Shift+Pause    - QUIT ARAnyM
- Ctrl+Pause     - REBOOT ARAnyM
- Alt+Pause      - enter integrated debugger (only if started with "-D")

- PrintScreen    - create a screenshot in actual directory

- Ctrl+Alt+G     - release the grabbed mouse so you can use it in other host
                 applications (Cmd+Esc on macOS).
                 Can be changed to other key combo in the SETUP.
                 Middle mouse does the same job.

- Scroll Lock    - switch between windowed and fullscreen mode


# More information

Read the [NEWS](NEWS) file for user visible changes.

Read [ChangeLog](ChangeLog) for internal changes.
Look at [TODO](TODO) if you want to help us.

Join our mailing list for ARAnyM users - the WEB interface for the list
is at https://groups.google.com/forum/#!forum/aranym

Visit https://github.com/aranym/ for latest information and source code.

Help us improve the Wiki documentation at https://github.com/aranym/aranym/wiki

The "Power Without The Price" is back!    https://aranym.github.io/


# License

ARAnyM is free software, distributed under the GNU General Public
License version 2 or (at your option) any later version.
See the COPYING file for details.
