#!/bin/bash
#
# Build ARAnyM.app and ARAnyM-MMU.app with the autotools build and the
# official SDL2 frameworks, and package them as a .dmg in $OUT.
#
# No JIT yet: it would only work on x86_64 (not on Apple Silicon).

set -e

. .github/scripts/env.sh

SDL2_VERSION=2.32.10
SDL2_IMAGE_VERSION=2.8.12
FWDIR=/Library/Frameworks
JOBS=`sysctl -n hw.ncpu`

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
	  { FRAMEWORK_SEARCH_PATHS="$FWDIR" ../configure --enable-sdl2 CPPFLAGS="-F$FWDIR" LDFLAGS="-F$FWDIR" "$@" || { tail -60 config.log; exit 1; }; } && \
	  make -j$JOBS )
	echo "::endgroup::"
}

build build-mmu --enable-fullmmu --enable-lilo
build build-std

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
	# arm64 executables must be signed; ad hoc, as there is no Developer ID
	for lib in "$app"/Contents/Frameworks/*.dylib; do
		[ -e "$lib" ] && codesign --force --sign - "$lib"
	done
	codesign --force --deep --sign - "$app"
	otool -L "$app/Contents/MacOS/aranym" "$app"/Contents/Frameworks/*.dylib
	# fail rather than ship an app that only starts on the build machine
	if otool -L "$app/Contents/MacOS/aranym" "$app"/Contents/Frameworks/*.dylib | grep -E '^[[:space:]]+/(usr/local|opt/homebrew)/'; then
		echo "::error::$2.app still links to libraries outside the bundle"
		exit 1
	fi
}
bundle build-std ARAnyM
bundle build-mmu ARAnyM-MMU
cp COPYING dmg/COPYING.txt
cp README.md dmg/README.txt
cp doc/config dmg/config.txt
cp doc/keymap dmg/keymap.txt

ARCHIVE="aranym-$(atag "macos-$(uname -m)").dmg"
hdiutil create -quiet -volname "ARAnyM $VERSION$VERSION_SUFFIX" -srcfolder dmg -format UDZO -ov "$OUT/$ARCHIVE"
echo "created $OUT/$ARCHIVE"
echo "::endgroup::"

ls -l "$OUT"
