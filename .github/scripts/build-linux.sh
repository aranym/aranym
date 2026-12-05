#!/bin/bash
#
# Build the Linux binaries (aranym, aranym-mmu and, where supported,
# aranym-jit), and package them as a tarball and as AppImages in $OUT.
#
# Environment:
#   UPDATE_REPO     owner/repo for the AppImage update information (optional)
#   UPDATE_RELEASE  release tag the AppImages update from (optional)

set -e

. .github/scripts/env.sh

prefix=/usr
bindir=$prefix/bin
BUILDROOT="$PWD/buildroot"
JOBS=`nproc`

case `uname -m` in
	x86_64) CPU_TYPE=x86_64; build_jit=true ;;
	aarch64) CPU_TYPE=aarch64; build_jit=false ;;	# no JIT for arm64
	*) echo "unsupported architecture `uname -m`" >&2; exit 1 ;;
esac

common_opts="--prefix=$prefix --enable-addressing=direct --enable-usbhost --enable-nfosmesa"

NO_CONFIGURE=1 ./autogen.sh

# configure and build in a separate directory: build <dir> <configure options>
build()
{
	local dir=$1
	shift
	echo "::group::build $dir ($*)"
	mkdir -p "$dir"
	( cd "$dir" && ../configure $common_opts "$@" && make -j$JOBS )
	echo "::endgroup::"
}

if $build_jit; then
	build build-jit --enable-jit-compiler --enable-jit-fpu
fi
build build-mmu --enable-lilo --enable-fullmmu
build build-std

rm -rf "$BUILDROOT"
make -C build-std DESTDIR="$BUILDROOT" install-strip
install -s -m 755 build-mmu/src/aranym "$BUILDROOT$bindir/aranym-mmu"
if $build_jit; then
	install -s -m 755 build-jit/src/aranym "$BUILDROOT$bindir/aranym-jit"
fi
# aratapif sets up the TAP network interface and needs to be suid root
chmod 4755 "$BUILDROOT$bindir/aratapif"

ARCHIVE="aranym-`atag linux-$CPU_TYPE`.tar.xz"
tar -C "$BUILDROOT" --owner=0 --group=0 --numeric-owner -cJf "$OUT/$ARCHIVE" .
echo "created $OUT/$ARCHIVE"

# source tarballs, once per release
if $IS_RELEASE && test "$CPU_TYPE" = x86_64; then
	echo "::group::source tarballs"
	# (all formats in one make run: separate dist-* targets each remove the
	# staging directory the next one needs)
	make -C build-std dist DIST_TARGETS="dist-gzip dist-bzip2 dist-xz"
	mv build-std/aranym-$VERSION.tar.* "$OUT/"
	echo "::endgroup::"
fi

echo "::group::AppImages"
mkdir -p appimage-build
(
	cd appimage-build
	export top_srcdir="$OLDPWD" BUILDROOT CPU_TYPE VERSION VERSION_SUFFIX SNAPSHOT_ID OUT UPDATE_REPO UPDATE_RELEASE
	bash "$top_srcdir/appimage/build.sh"
)
echo "::endgroup::"

ls -l "$OUT"
