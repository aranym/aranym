#!/bin/bash
#
# Install the Homebrew packages the macOS build needs, reusing the ones
# built on an earlier run.
#
# Homebrew has few ready-made packages for Intel Macs, so there it builds
# libslirp's dependencies (glib, and Python for glib) from source, which
# takes more than an hour. The workflow caches brew-kegs.tar: the packages
# (kegs) the installation added to the Cellar. When it was restored, they
# are put back and linked, and brew install finds them installed.

set -e

FORMULAS="autoconf automake dylibbundler mpfr jpeg-turbo libslirp pkgconf"
CACHE=brew-kegs.tar
CELLAR=`brew --cellar`
PREFIX=`brew --prefix`

# Don't upgrade what the runner image already has (that rebuilt cmake from
# source for half an hour), and let the packages replace files the image
# already has in the prefix (Python's bin/idle3.x).
export HOMEBREW_NO_INSTALL_UPGRADE=1 HOMEBREW_NO_AUTO_UPDATE=1

if test -f "$CACHE"; then
	echo "::group::restore cached Homebrew packages"
	tar -xf "$CACHE" -C "$CELLAR"
	for keg in `tar -tf "$CACHE" | sed -n 's|^\([^/]*\)/\([^/]*\)/$|\1/\2|p' | sort -u`; do
		name=${keg%/*}
		# the opt link is what dependents use, also for keg-only packages
		ln -sfn "../Cellar/$keg" "$PREFIX/opt/$name"
		brew link --overwrite "$name" >/dev/null 2>&1 || echo "($name is keg-only)"
	done
	echo "::endgroup::"
fi

ls "$CELLAR" > kegs-before.txt
brew install --overwrite $FORMULAS
ls "$CELLAR" > kegs-after.txt

if ! test -f "$CACHE"; then
	# the packages this installation added, to be cached for the next run
	new=`comm -13 kegs-before.txt kegs-after.txt`
	echo "new packages: $new"
	if test -n "$new"; then
		( cd "$CELLAR" && tar -cf - $new ) > "$CACHE"
		ls -l "$CACHE"
	fi
fi
rm -f kegs-before.txt kegs-after.txt
