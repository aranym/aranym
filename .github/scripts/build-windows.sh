#!/bin/bash
#
# Build the Windows binaries with 64-bit Cygwin and package them as a
# portable zip and an NSIS installer in $OUT. Run in a Cygwin bash.
#
# The executables use Cygwin's POSIX layer, but the MinGW build of SDL2
# (so that no X server is needed).
#
# No JIT: its x86_64 code generator selects the Microsoft calling
# convention with _WIN32, which Cygwin's gcc does not define.

set -e

. .github/scripts/env.sh

datefile=version_date.h
MINGW_ROOT=/usr/x86_64-w64-mingw32/sys-root/mingw
CONFIGURE_ARGS="--prefix=/usr --enable-usbhost --with-sdl2-prefix=$MINGW_ROOT"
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

build aranym-mmu --enable-fullmmu --enable-lilo
build aranym
make clean
for exe in aranym aranym-mmu; do
	mv "$exe.tmp" "$exe.exe"
done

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
cp -a aranym.exe aranym-mmu.exe "$distdir"
for exe in aranym.exe aranym-mmu.exe; do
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
