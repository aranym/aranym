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
	x86_64) CPU_TYPE=x86_64; build_jit=true; test_arm64_jit=false ;;
	# the AArch64 JIT is experimental: built and tested, but not shipped
	aarch64) CPU_TYPE=aarch64; build_jit=false; test_arm64_jit=true ;;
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

if $test_arm64_jit; then
	build build-arm64-jit --enable-jit-compiler --enable-jit-fpu --enable-arm64-jit

	echo "::group::AArch64 JIT tests"
	emutos=emutos-aranym-1.4
	curl -sSfL -o "$emutos.zip" "https://downloads.sourceforge.net/project/emutos/emutos/1.4/$emutos.zip"
	echo "a7b78a8ce8dfe8b6940b8a9556808b24aae5674ff481b9b6e6388bd9bb8ec6b2  $emutos.zip" | sha256sum -c -
	unzip -q -o "$emutos.zip" "$emutos/emutos-aranym.img"
	python3 tests/arm64-guest/run.py --fpu-jit --emulator build-arm64-jit/src/aranym \
		--firmware "$emutos/emutos-aranym.img" --output arm64-jit-results/guest
	python3 tests/arm-fpu/run.py --emulator build-arm64-jit/src/aranym \
		--firmware "$emutos/emutos-aranym.img" --output arm64-jit-results/fpu
	echo "::endgroup::"
fi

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
