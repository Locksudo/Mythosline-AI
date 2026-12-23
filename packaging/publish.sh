#!/bin/sh
# Publishes a release of the repository (BRIEF-S7-16, design section 20). Only the job `publish` in
# .github/workflows/build.yml runs it, for a version tag that has been pushed:
#
#   sh packaging/publish.sh <tag> <directory of the two archives>
#
# adds a file of the archives' SHA-256 sums, SHA256SUMS, and makes the release with GitHub's `gh`, marked as a
# pre-release if the tag has a '-' in it, with packaging/RELEASE_NOTES.md as its text. It refuses a directory
# that does not hold exactly the tag's two archives, and `gh` refuses a tag that is not in the repository or
# has a release already.
set -eu
tag=$1
version=${tag#v}
notes=$(cd "$(dirname "$0")" && pwd)/RELEASE_NOTES.md
cd "$2"

linux=mythosline-$version-linux-x86_64.tar.gz
windows=mythosline-$version-windows-x86_64.zip
if [ "$(ls)" != "$(printf '%s\n%s' "$linux" "$windows")" ]; then
    echo "$2 does not hold exactly $linux and $windows:" >&2
    ls >&2
    exit 1
fi
sha256sum "$linux" "$windows" > SHA256SUMS
cat SHA256SUMS

case $tag in
    *-*) set -- --prerelease ;;
    *) set -- ;;
esac
gh release create "$tag" --verify-tag --title "Mythosline-AI $version" --notes-file "$notes" "$@" \
    "$linux" "$windows" SHA256SUMS
