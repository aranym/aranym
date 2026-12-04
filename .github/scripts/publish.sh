#!/bin/bash
#
# Publish the built files (in the directory given as argument) on GitHub:
# - for a release tag ARANYM_x_y_z: as a draft release, to be reviewed,
#   given release notes and published by hand
# - otherwise: as the "snapshot" pre-release, whose tag is moved to the
#   built commit and whose files are replaced
#
# Needs GH_TOKEN with contents: write, GITHUB_REF and GITHUB_SHA.

set -e

dir=${1:?usage: $0 <directory>}
. .github/scripts/env.sh

files=("$dir"/*)
test -e "${files[0]}" || { echo "nothing to publish in $dir" >&2; exit 1; }
ls -l "$dir"

if $IS_RELEASE; then
	tag=${GITHUB_REF#refs/tags/}
	if gh release view "$tag" > /dev/null 2>&1; then
		echo "release $tag exists, replacing its files"
		gh release upload "$tag" "${files[@]}" --clobber
	else
		gh release create "$tag" "${files[@]}" --draft --verify-tag \
			--title "ARAnyM $VERSION" \
			--notes "ARAnyM $VERSION (draft created by the build workflow: add the release notes and publish)"
	fi
	exit 0
fi

tag=snapshot
date=`date -u '+%Y-%m-%d %H:%M UTC'`
notes="Latest development snapshot, built automatically from commit $GITHUB_SHA on $date.

These binaries are untested. For a stable version use the [latest release](https://github.com/$GITHUB_REPOSITORY/releases/latest)."

# move the tag to the built commit
git push --force origin "$GITHUB_SHA:refs/tags/$tag"

if ! gh release view "$tag" > /dev/null 2>&1; then
	gh release create "$tag" --prerelease --verify-tag --title "Development snapshot" --notes "$notes"
fi

# upload the new files first, then remove the old ones, so that the
# release never stays empty
old=`gh release view "$tag" --json assets --jq '.assets[].name'`
gh release upload "$tag" "${files[@]}" --clobber
for name in $old; do
	keep=false
	for f in "${files[@]}"; do
		test "`basename "$f"`" = "$name" && keep=true
	done
	$keep || gh release delete-asset "$tag" "$name" --yes
done

gh release edit "$tag" --prerelease --notes "$notes"
