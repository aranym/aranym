#!/bin/bash
#
# Build ARAnyM.app, ARAnyM-MMU.app and, on Apple Silicon, ARAnyM-JIT.app
# with the autotools build and the official SDL2 frameworks, and package
# them as a .dmg in $OUT.
#
# The JIT is built only on Apple Silicon, with the AArch64 JIT compiler,
# and shipped only if its tests pass. (The x86_64 JIT is not built for
# macOS.)

set -e

. .github/scripts/env.sh

SDL2_VERSION=2.32.10
SDL2_IMAGE_VERSION=2.8.12
FWDIR=/Library/Frameworks
JOBS=`sysctl -n hw.ncpu`
# Homebrew (mpfr, libjpeg): /usr/local on Intel, where the compiler
# searches anyway, but /opt/homebrew on Apple Silicon, where it does not
BREW=`brew --prefix`

echo "::group::SDL2 frameworks"
for dmg in "SDL2-$SDL2_VERSION.dmg|https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.dmg" \
	   "SDL2_image-$SDL2_IMAGE_VERSION.dmg|https://github.com/libsdl-org/SDL_image/releases/download/release-$SDL2_IMAGE_VERSION/SDL2_image-$SDL2_IMAGE_VERSION.dmg"; do
	file=${dmg%%|*}
	curl -sSfL -o "$file" "${dmg#*|}"
	mnt=`mktemp -d`
	hdiutil attach -quiet -nobrowse -readonly -mountpoint "$mnt" "$file"
	sudo cp -R "$mnt"/*.framework "$FWDIR"/
	hdiutil detach -quiet "$mnt"
	rm -f "$file"
done
ls "$FWDIR"
echo "::endgroup::"

NO_CONFIGURE=1 ./autogen.sh

# build <dir> <configure options>
build()
{
	local dir=$1
	shift
	echo "::group::build $dir ($*)"
	mkdir -p "$dir"
	# current toolchains no longer search /Library/Frameworks by default
	# (FRAMEWORK_SEARCH_PATHS is for configure finding its location)
	( cd "$dir" && \
	  { FRAMEWORK_SEARCH_PATHS="$FWDIR" ../configure --enable-sdl2 CPPFLAGS="-F$FWDIR -I$BREW/include" LDFLAGS="-F$FWDIR -L$BREW/lib" "$@" || { tail -60 config.log; exit 1; }; } && \
	  make -j$JOBS )
	echo "::endgroup::"
}

# the options the Xcode project always used for the macOS releases: the
# classic file names in the config folder (config, nvram, keymap rather
# than org.aranym.amcfg etc.), and only Ctrl (not also Cmd) as Atari Control
mac_opts="--with-classicconfig --enable-ctrlkey=ctrl --enable-slirp"
build build-mmu $mac_opts --enable-fullmmu --enable-lilo
build build-std $mac_opts
case `uname -m` in
	arm64) build_jit=true
		build build-jit $mac_opts --enable-jit-compiler --enable-jit-fpu ;;	# AArch64 JIT by default
	*) build_jit=false ;;
esac

echo "::group::package"
rm -rf dmg
mkdir dmg
# bundle <build dir> <app name>
bundle()
{
	local app="dmg/$2.app"
	cp -R "$1/src/ARAnyM.app" "$app"
	mkdir -p "$app/Contents/Frameworks"
	cp -R "$FWDIR/SDL2.framework" "$FWDIR/SDL2_image.framework" "$app/Contents/Frameworks/"
	install_name_tool -add_rpath @executable_path/../Frameworks "$app/Contents/MacOS/aranym"
	strip "$app/Contents/MacOS/aranym"
	# copy the Homebrew libraries configure found (libjpeg, libmpfr, libgmp,
	# ...) and their dependencies into the bundle, and point the executable
	# at those copies
	dylibbundler -of -b -x "$app/Contents/MacOS/aranym" \
		-d "$app/Contents/Frameworks" -p @executable_path/../Frameworks/
	# the bundled libraries; there may be none (e.g. when configure found
	# no Homebrew libraries)
	local libs=() lib
	for lib in "$app"/Contents/Frameworks/*.dylib; do
		[ -e "$lib" ] && libs+=("$lib")
	done
	# arm64 executables must be signed; ad hoc, as there is no Developer ID
	for lib in "${libs[@]}"; do
		codesign --force --sign - "$lib"
	done
	codesign --force --deep --sign - "$app"
	otool -L "$app/Contents/MacOS/aranym" "${libs[@]}"
	# fail rather than ship an app that only starts on the build machine
	if otool -L "$app/Contents/MacOS/aranym" "${libs[@]}" | grep -E '^[[:space:]]+/(usr/local|opt/homebrew)/'; then
		echo "::error::$2.app still links to libraries outside the bundle"
		exit 1
	fi
}
bundle build-std ARAnyM
bundle build-mmu ARAnyM-MMU
if $build_jit; then
	bundle build-jit ARAnyM-JIT
	echo "::group::AArch64 JIT tests"
	# the tests run the app as shipped, plus the EmuTOS image ARAnyM itself
	# downloads when no OS is found, which they expect in its Resources
	rm -rf jit-test
	mkdir jit-test
	cp -R dmg/ARAnyM-JIT.app jit-test/
	curl -sSfL -o jit-test/ARAnyM-JIT.app/Contents/Resources/emutos-aranym.img \
		https://aranym.github.io/download/emutos-aranym.img
	codesign --force --deep --sign - jit-test/ARAnyM-JIT.app
	python3 tests/arm64-guest/run.py --fpu-jit --app jit-test/ARAnyM-JIT.app \
		--output arm64-jit-results/guest
	python3 tests/arm-fpu/run.py --app jit-test/ARAnyM-JIT.app \
		--output arm64-jit-results/fpu
	echo "::endgroup::"
fi
cp COPYING dmg/COPYING.txt
cp README.md dmg/README.txt
cp doc/config dmg/config.txt
cp doc/keymap dmg/keymap.txt

ARCHIVE="aranym-$(atag "macos-$(uname -m)").dmg"
hdiutil create -quiet -volname "ARAnyM $VERSION$VERSION_SUFFIX" -srcfolder dmg -format UDZO -ov "$OUT/$ARCHIVE"
echo "created $OUT/$ARCHIVE"
echo "::endgroup::"

ls -l "$OUT"
