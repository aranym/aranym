#!/bin/bash
#
# Build the Linux binaries (aranym, aranym-mmu and aranym-jit), and
# package them as a tarball and as AppImages in $OUT.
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
	x86_64) CPU_TYPE=x86_64
		jit_opts="--enable-jit-compiler --enable-jit-fpu"
		test_arm64_jit=false
		test_x86_jit=true ;;
	# the AArch64 JIT is new: shipped only if its tests pass
	aarch64) CPU_TYPE=aarch64
		jit_opts="--enable-jit-compiler --enable-jit-fpu"	# AArch64 JIT by default
		test_arm64_jit=true
		test_x86_jit=false ;;
	*) echo "unsupported architecture `uname -m`" >&2; exit 1 ;;
esac

common_opts="--prefix=$prefix --enable-addressing=direct --enable-usbhost --enable-nfosmesa --enable-slirp"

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

build build-jit $jit_opts
build build-mmu --enable-lilo --enable-fullmmu
build build-std

if $test_x86_jit; then
	echo "::group::x86 JIT tests"
	curl -sSfL -o emutos-aranym.img https://aranym.github.io/download/emutos-aranym.img
	python3 tests/jit-guest/run.py --emulator build-jit/src/aranym \
		--firmware emutos-aranym.img
	echo "::endgroup::"
fi

if $test_arm64_jit; then
	echo "::group::AArch64 JIT tests"
	# the EmuTOS image ARAnyM itself downloads when no OS is found
	curl -sSfL -o emutos-aranym.img https://aranym.github.io/download/emutos-aranym.img
	python3 tests/arm64-guest/run.py --fpu-jit --emulator build-jit/src/aranym \
		--firmware emutos-aranym.img --output arm64-jit-results/guest
	python3 tests/arm-fpu/run.py --emulator build-jit/src/aranym \
		--firmware emutos-aranym.img --output arm64-jit-results/fpu
	python3 tests/jit-guest/run.py --arm64-witness --emulator build-jit/src/aranym \
		--firmware emutos-aranym.img
	# a JITCacheSize beyond the AArch64 branch range is clamped
	python3 tests/jit-guest/run.py --arm64-witness --emulator build-jit/src/aranym \
		--firmware emutos-aranym.img --jit-cache-size 204800 \
		--expect-jit-log "JITCacheSize 204800 KB is too large"
	# a host that refuses RWX memory falls back to the interpreter
	cc -shared -fPIC -o denyrwx.so tests/jit-guest/denyrwx.c
	python3 tests/jit-guest/run.py --arm64-witness --emulator build-jit/src/aranym \
		--firmware emutos-aranym.img --jit-preload denyrwx.so \
		--expect-jit-log "JIT disabled" --expect-interpreted
	echo "::endgroup::"
fi

echo "::group::SLIRP networking test"
test -f emutos-aranym.img || curl -sSfL -o emutos-aranym.img https://aranym.github.io/download/emutos-aranym.img
python3 tests/slirp/run.py --emulator build-std/src/aranym --firmware emutos-aranym.img \
	--output slirp-results
echo "::endgroup::"

rm -rf "$BUILDROOT"
make -C build-std DESTDIR="$BUILDROOT" install-strip
install -s -m 755 build-mmu/src/aranym "$BUILDROOT$bindir/aranym-mmu"
install -s -m 755 build-jit/src/aranym "$BUILDROOT$bindir/aranym-jit"
# aratapif sets up the TAP network interface and needs to be suid root
chmod 4755 "$BUILDROOT$bindir/aratapif"

ARCHIVE="aranym-`atag linux-$CPU_TYPE`.tar.xz"
tar -C "$BUILDROOT" --owner=0 --group=0 --numeric-owner -cJf "$OUT/$ARCHIVE" .
echo "created $OUT/$ARCHIVE"

# source tarball, built on every x86_64 run and compiled in a clean
# directory, so that a file missing from Makefile.am shows up here and
# not in the distributions; published only for a release
if test "$CPU_TYPE" = x86_64; then
	echo "::group::source tarballs"
	if $IS_RELEASE; then
		# (all formats in one make run: separate dist-* targets each remove
		# the staging directory the next one needs)
		make -C build-std dist DIST_TARGETS="dist-gzip dist-bzip2 dist-xz"
		disttar=build-std/aranym-$VERSION.tar.gz
	else
		# check-news refuses a version that NEWS doesn't mention yet, as is
		# normal between releases: name the test tarball after the last
		# version in NEWS instead
		newsversion=`sed -n 's/^.* - version \([0-9.]*\) released$/\1/p' NEWS | head -n 1`
		make -C build-std dist VERSION="$newsversion"
		disttar=build-std/aranym-$newsversion.tar.gz
	fi
	# with the optional parts on that the distributions use (JIT, MMU, the
	# Linux and NetBSD loaders), since their files are compiled only then
	for opts in "--enable-jit-compiler --enable-jit-fpu" "--enable-fullmmu --enable-lilo --enable-netbsd"; do
		rm -rf disttest
		mkdir disttest
		tar -C disttest -xzf "$disttar"
		( cd disttest/aranym-* && ./configure $common_opts $opts && make -j$JOBS )
	done
	rm -rf disttest
	if $IS_RELEASE; then
		mv build-std/aranym-$VERSION.tar.* "$OUT/"
	else
		rm -f "$disttar"
	fi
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
