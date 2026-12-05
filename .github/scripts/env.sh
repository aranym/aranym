# shellcheck shell=bash
# Common settings for the CI build scripts. Use as: . .github/scripts/env.sh
#
# Sets:
#   VERSION     from src/include/version.h, e.g. 1.2.0
#   SHORT_ID    short commit id
#   IS_RELEASE  true when building a release tag (ARANYM_x_y_z)
#   VERSION_SUFFIX empty for releases, else "-dev" (appended to VERSION
#               in file names, so snapshots do not look like the release)
#   SNAPSHOT_ID empty for releases, else SHORT_ID (appended to file names)
#   OUT         directory collecting the files to publish

versfile=src/include/version.h
major=`sed -n -e 's/#define[[:space:]]*VER_MAJOR[[:space:]]*\([0-9]*\).*/\1/p' $versfile`
minor=`sed -n -e 's/#define[[:space:]]*VER_MINOR[[:space:]]*\([0-9]*\).*/\1/p' $versfile`
micro=`sed -n -e 's/#define[[:space:]]*VER_MICRO[[:space:]]*\([0-9]*\).*/\1/p' $versfile`
VERSION=$major.$minor.$micro

if test -n "$GITHUB_SHA"; then
	SHORT_ID=`echo $GITHUB_SHA | cut -c1-7`
else
	SHORT_ID=`git rev-parse --short=7 HEAD`
fi

case "$GITHUB_REF" in
	refs/tags/ARANYM_*)
		IS_RELEASE=true
		VERSION_SUFFIX=
		SNAPSHOT_ID=
		# makes version_date.h say "(release)" instead of "-dev ... (git:...)"
		touch .isrelease
		;;
	*)
		IS_RELEASE=false
		VERSION_SUFFIX=-dev
		SNAPSHOT_ID=$SHORT_ID
		;;
esac

# file name tag: <version>[-dev]-<platform>[-<commit>]
atag()
{
	echo "${VERSION}${VERSION_SUFFIX}-$1${SNAPSHOT_ID:+-$SNAPSHOT_ID}"
}

OUT="${OUT:-$PWD/out}"
mkdir -p "$OUT"

export VERSION VERSION_SUFFIX SHORT_ID IS_RELEASE SNAPSHOT_ID OUT
echo "VERSION=$VERSION$VERSION_SUFFIX SHORT_ID=$SHORT_ID IS_RELEASE=$IS_RELEASE"
