#!/bin/bash
#
# Build the Windows binaries with 64-bit Cygwin and package them as a
# portable zip and an NSIS installer in $OUT. Run in a Cygwin bash.
#
# The executables use Cygwin's POSIX layer, but the MinGW build of SDL2
# (so that no X server is needed).

set -e

. .github/scripts/env.sh

datefile=version_date.h

# The official MinGW builds of SDL2 and SDL2_image. Cygwin's
# mingw64-x86_64-SDL2 package is stuck at SDL 2.0.7 (2017).
SDL2_VERSION=2.32.10
SDL2_SHA256=83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2
SDL2_IMAGE_VERSION=2.8.12
SDL2_IMAGE_SHA256=85a03645d05c59aa3e76a05347fb94887e4e34d23bae6dd22aa3571a2dde9012
MINGW_ROOT=/opt/sdl2-mingw/x86_64-w64-mingw32
# Cygwin has no libslirp package: build it, with a fix for its DNS
LIBSLIRP_VERSION=4.9.9
LIBSLIRP_SHA256=687025a9920bbb2ac22359b7fba0a29f445d2707d40e3177b1c4609f5cadf2e3

# fetch <url> <sha256>: download and unpack a MinGW development tarball
# into MINGW_ROOT
fetch()
{
	local url=$1 sha256=$2 tmp=`mktemp -d`
	curl -sSfL --retry 3 -o "$tmp/devel.tar.gz" "$url"
	echo "$sha256 *$tmp/devel.tar.gz" | sha256sum -c -
	tar -xzf "$tmp/devel.tar.gz" -C "$tmp"
	mkdir -p "$MINGW_ROOT"
	cp -a "$tmp"/*/x86_64-w64-mingw32/. "$MINGW_ROOT"
	rm -rf "$tmp"
}
echo "::group::SDL2 $SDL2_VERSION, SDL2_image $SDL2_IMAGE_VERSION"
rm -rf "$MINGW_ROOT"
fetch https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-devel-$SDL2_VERSION-mingw.tar.gz $SDL2_SHA256
fetch https://github.com/libsdl-org/SDL_image/releases/download/release-$SDL2_IMAGE_VERSION/SDL2_image-devel-$SDL2_IMAGE_VERSION-mingw.tar.gz $SDL2_IMAGE_SHA256
"$MINGW_ROOT/bin/sdl2-config" --version
echo "::endgroup::"

echo "::group::libslirp $LIBSLIRP_VERSION"
tmp=`mktemp -d`
curl -sSfL --retry 3 -o "$tmp/libslirp.tar.gz" \
	https://gitlab.freedesktop.org/slirp/libslirp/-/archive/v$LIBSLIRP_VERSION/libslirp-v$LIBSLIRP_VERSION.tar.gz
echo "$LIBSLIRP_SHA256 *$tmp/libslirp.tar.gz" | sha256sum -c -
tar -xzf "$tmp/libslirp.tar.gz" -C "$tmp"
patch -d "$tmp/libslirp-v$LIBSLIRP_VERSION" -p1 < .github/scripts/libslirp-cygwin-dns.patch
meson setup --prefix=/usr --buildtype=release "$tmp/build" "$tmp/libslirp-v$LIBSLIRP_VERSION"
ninja -C "$tmp/build" install
rm -rf "$tmp"
pkg-config --modversion slirp
echo "::endgroup::"

# what the patched libslirp gets as the host's DNS servers (from the
# Windows settings, as Cygwin normally has no /etc/resolv.conf)
echo "::group::DNS servers from Cygwin's resolver"
ls -l /etc/resolv.conf 2>/dev/null || echo "no /etc/resolv.conf"
tmp=`mktemp -d`
cat > "$tmp/dns.c" <<'EOF'
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <resolv.h>
int main(void)
{
	struct __res_state state;
	memset(&state, 0, sizeof(state));
	if (res_ninit(&state) != 0)
		return puts("res_ninit failed"), 1;
	for (int i = 0; i < state.nscount && i < MAXNS; i++)
		printf("%s\n", inet_ntoa(state.nsaddr_list[i].sin_addr));
	res_nclose(&state);
	return state.nscount ? 0 : 1;
}
EOF
gcc -o "$tmp/dns.exe" "$tmp/dns.c" && "$tmp/dns.exe"
rm -rf "$tmp"
echo "::endgroup::"

CONFIGURE_ARGS="--prefix=/usr --enable-usbhost --enable-slirp --with-sdl2-prefix=$MINGW_ROOT"
JOBS=`nproc`

# the checkout belongs to another (Windows) user, which Cygwin's git
# refuses as "dubious ownership"; it is needed for the version date
git config --global --add safe.directory "$PWD"

NO_CONFIGURE=1 ./autogen.sh
make -f Makefile.am top_srcdir=. "$datefile"
DATE=`sed -n -e 's/#define[[:space:]]*VERSION_DATE[[:space:]]*"\([^"]*\)"/\1/p' $datefile`
DATE=${DATE#-dev}	# the README shows the date, not the version
echo "DATE=$DATE"

# build <exe name> <configure options>
build()
{
	local exe=$1
	shift
	echo "::group::build $exe ($*)"
	./configure $CONFIGURE_ARGS "$@"
	make clean
	make -j$JOBS
	strip aranym.exe
	mv aranym.exe "$exe.tmp"
	echo "::endgroup::"
}

build aranym-jit --enable-jit-compiler --enable-jit-fpu
build aranym-mmu --enable-fullmmu --enable-lilo
build aranym
make clean
for exe in aranym aranym-mmu aranym-jit; do
	mv "$exe.tmp" "$exe.exe"
done

echo "::group::SLIRP networking test"
test -f emutos-aranym.img || curl -sSfL --retry 3 -o emutos-aranym.img https://aranym.github.io/download/emutos-aranym.img
PATH="$MINGW_ROOT/bin:$PATH" python3 tests/slirp/run.py --emulator aranym.exe --firmware emutos-aranym.img \
	--output slirp-results
echo "::endgroup::"

echo "::group::package"
distname="aranym-$VERSION$VERSION_SUFFIX"
distdir="$PWD/dist/$distname"
rm -rf "$PWD/dist"
mkdir -p "$distdir/doc" "$distdir/aranym"

cp -a COPYING "$distdir/COPYING.txt"
sed -e "s|@VERSION@|$VERSION$VERSION_SUFFIX|g" -e "s|@DATE@|$DATE|g" README-cygwin.in > "$distdir/README.txt"
for f in AUTHORS BUGS ChangeLog FAQ INSTALL NEWS TODO; do
	cp -a $f "$distdir/doc/$f.txt"
done
cp -a README.md "$distdir/doc/README.txt"
cp -a doc/config "$distdir/doc/config.txt"
cp -a doc/keymap "$distdir/doc/keymap.txt"
for f in logo.bmp wm_icon.bmp; do
	cp -a data/$f "$distdir/aranym/$f"
done
# text files with DOS line endings
( cd "$distdir"
  for f in doc/* *.txt; do
	sed -e 's/\r$//' -e 's/$/\r/' "$f" > "$f.tmp"
	touch -r "$f" "$f.tmp"
	mv "$f.tmp" "$f"
  done
)

# copy the executables and all the DLLs they need, except the system ones;
# the MinGW DLLs are found through PATH
gcc -O2 -mwin32 tools/ldd.c -o ldd.exe
cp -a aranym.exe aranym-mmu.exe aranym-jit.exe "$distdir"
for exe in aranym.exe aranym-mmu.exe aranym-jit.exe; do
	PATH="$MINGW_ROOT/bin:$PATH" ./ldd.exe --path $exe || true
done | sort -u > dlls.txt
# api-ms-win-* and ext-ms-win-* are API sets, virtual DLLs resolved by Windows
if grep '^notfound:' dlls.txt | grep -v -i -e '^notfound:api-ms-' -e '^notfound:ext-ms-'; then
	echo "::error::DLLs not found"
	exit 1
fi
while IFS= read -r dll; do
	case "`echo "$dll" | tr '[A-Z]' '[a-z]'`" in
	notfound:* | */system32/* | */syswow64/* | */windows/* | *.exe) continue ;;
	esac
	echo "bundling $dll"
	cp -a "$dll" "$distdir"
done < dlls.txt
rm -f dlls.txt
rm -f ldd.exe

ARCHIVE="aranym-`atag windows-x86_64`-portable.zip"
SETUP_EXE="aranym-`atag windows-x86_64`-setup.exe"
# the zip is portable: portable.txt next to the executables makes them
# keep their configuration and NVRAM in the program folder
printf 'This file makes ARAnyM keep its configuration (config) and NVRAM (nvram)\r\nin this folder instead of the user profile. Delete it to use %%USERPROFILE%%\\.aranym.\r\n' > "$distdir/portable.txt"
( cd dist && zip -qr "$OUT/$ARCHIVE" "$distname" )
rm -f "$distdir/portable.txt"
echo "created $OUT/$ARCHIVE"

nsis=
for f in "/cygdrive/c/Program Files (x86)/NSIS/makensis.exe" "/cygdrive/c/Program Files/NSIS/makensis.exe"; do
	test -x "$f" && nsis=$f && break
done
if test -n "$nsis"; then
	( cd "$distdir"
	  find . -type d | sed -e 's|^./\(.*\)$|${CreateDirectory} "$INSTDIR\\\1"|' -e '/^\.$/d' | tr '/' '\\' > ../aranym.files
	  find . -type f | sed -e 's|^./\(.*\)$|${File} "\1"|' | tr '/' '\\' >> ../aranym.files
	  "$nsis" -V2 -NOCD -DVER_MAJOR=$major -DVER_MINOR=$minor -DVER_MICRO=$micro -DSDL=-sdl2 -DWIN64 \
		"-DOUTFILE=`cygpath -w "$OUT/$SETUP_EXE"`" "`cygpath -m "$OLDPWD/tools/aranym.nsi"`"
	  rm -f ../aranym.files
	)
	echo "created $OUT/$SETUP_EXE"
else
	echo "::warning::NSIS not found, no installer created"
fi
echo "::endgroup::"

ls -l "$OUT"
