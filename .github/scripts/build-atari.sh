#!/bin/bash
#
# Build the Atari-side drivers and tools (the m68k binaries from atari/)
# and package them as a zip in $OUT, in the same layout as the Linux
# packages install them in share/aranym/atari.
#
# Needs the m68k-atari-mint cross compiler, MiNTLib, GEMlib and LDG,
# e.g. from Vincent Riviere's Ubuntu PPA (ppa:vriviere/ppa), in PATH.
#
# The build is done in a temporary copy of atari/, so the source tree
# stays clean.

set -e

. .github/scripts/env.sh

CROSS=m68k-atari-mint-
if ! command -v ${CROSS}gcc > /dev/null; then
	echo "${CROSS}gcc not found in PATH" >&2
	exit 1
fi
${CROSS}gcc --version | head -1

topdir=$PWD
work=`mktemp -d`
trap 'rm -rf "$work"' EXIT
cp -a atari "$work/"
src="$work/atari"

# build <dir> [make arguments]
build()
{
	local dir=$1
	shift
	echo "::group::build $dir"
	make -C "$src/$dir" "$@"
	echo "::endgroup::"
}

build hostfs/metados
build nfcdrom
build nfjpeg
build nfpci
build nfstderr
build network/ethernet/nfeth-config
# nfosmesa: the PPA's ldg.h lacks the const qualifiers that the sources
# expect, so these warnings must not be errors (same flags otherwise)
build nfosmesa CFLAGS="-O2 -fomit-frame-pointer -Wall -I. -DTGL_ENABLE_CHECKS"

echo "::group::package"
distname="aranym-`atag atari`"
dist="$work/dist/$distname"
mkdir -p "$dist/hostfs" "$dist/nfcdrom" "$dist/nfjpeg" "$dist/nfpci" \
	"$dist/nfstderr" "$dist/network" "$dist/nfosmesa/m68k" "$dist/nfosmesa/v4e"

cp -a "$src/newdesk.inf" "$src/mmusetup.cnf" "$dist/"
cp -a "$src/hostfs/metados/hostfs.dos" "$src/hostfs/bdconfig.sys" "$src/hostfs/README" "$dist/hostfs/"
cp -a "$src/nfcdrom/nfcdrom.bos" "$dist/nfcdrom/"
cp -a "$src/nfjpeg/nfjpeg.prg" "$dist/nfjpeg/"
cp -a "$src/nfpci/nfpci.prg" "$dist/nfpci/"
cp -a "$src/nfstderr/nfstderr.bos" "$dist/nfstderr/"
cp -a "$src/network/ethernet/nfeth-config/nfeth-config" \
	"$src/network/ethernet/nfeth-config/eth0-config.sh" \
	"$src/network/ethernet/README" "$dist/network/"
cp -a "$src/nfosmesa/m68k/"*.ldg "$src/nfosmesa/m68k/"*.slb "$dist/nfosmesa/m68k/"
cp -a "$src/nfosmesa/v4e/"*.ldg "$dist/nfosmesa/v4e/"
cp -a "$src/nfosmesa/README" "$dist/nfosmesa/"
cp -a COPYING "$dist/COPYING"

cat > "$dist/README" <<EOF
ARAnyM $VERSION$VERSION_SUFFIX - Atari-side drivers and tools
built from https://github.com/aranym/aranym commit $SHORT_ID

These run inside the emulated Atari and talk to ARAnyM through its
native features:

hostfs/hostfs.dos     BetaDOS/MetaDOS driver giving TOS access to host
                      folders (see hostfs/README and bdconfig.sys)
nfcdrom/nfcdrom.bos   BetaDOS/MetaDOS driver for the host CD-ROM drives
nfjpeg/nfjpeg.prg     JPEG decoder driver (_JPD cookie) using the host
nfpci/nfpci.prg       PCI BIOS driver (_PCI cookie) for the host's PCI
                      devices
nfstderr/nfstderr.bos BetaDOS/MetaDOS driver writing to the host's stderr
network/nfeth-config  FreeMiNT tool configuring its NatFeat ethernet
                      driver nfeth.xif (with an example eth0-config.sh,
                      see network/README)
nfosmesa/             OpenGL (tiny_gl and osmesa) LDG and SLB libraries
                      using the host's OSMesa (see nfosmesa/README)
newdesk.inf           TOS desktop configuration (NEWDESK.INF)
mmusetup.cnf          configuration for SET_MMU.PRG

FreeMiNT comes with its own ARAnyM drivers (hostfs.xfs, nfeth.xif, ...).
EOF

# text files with DOS line endings
( cd "$dist"
  for f in README COPYING hostfs/README hostfs/bdconfig.sys network/README nfosmesa/README newdesk.inf; do
	sed -e 's/\r$//' -e 's/$/\r/' "$f" > "$f.tmp"
	touch -r "$f" "$f.tmp"
	mv "$f.tmp" "$f"
  done
)

ARCHIVE="$distname.zip"
rm -f "$OUT/$ARCHIVE"
( cd "$work/dist" && zip -qr "$OUT/$ARCHIVE" "$distname" )
echo "created $OUT/$ARCHIVE"
echo "::endgroup::"

ls -l "$OUT/$ARCHIVE"
