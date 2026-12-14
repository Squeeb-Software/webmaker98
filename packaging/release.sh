#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes a release:  packaging/release.sh <version> <release-notes.md>
#
#   packaging/release.sh 2.0.1 notes.md        -> full release (reaches apt users)
#   packaging/release.sh 2.1.0-beta.1 notes.md -> pre-release (GitHub download only)
#
# It sets the version (in the VERSION file), commits it, tags it with the notes and pushes. GitHub
# then builds the .deb files, publishes the release and updates the APT repository
# (.github/workflows/release.yml).
set -eu

VER=${1:-}
NOTES=${2:-}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

fail() { echo "release.sh: $*" >&2; exit 1; }

[ -n "$VER" ] && [ -n "$NOTES" ] || fail "usage: packaging/release.sh <version> <release-notes.md>"
echo "$VER" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+(-(alpha|beta|rc)\.[0-9]+)?$' \
    || fail "version should look like 2.0.1 or 2.1.0-beta.1"
[ -f "$NOTES" ] || fail "no notes file: $NOTES"
[ "$(git rev-parse --abbrev-ref HEAD)" = "main" ] || fail "switch to the main branch first"
[ -z "$(git status --porcelain --untracked-files=no)" ] || fail "commit or stash your changes first"
git rev-parse -q --verify "refs/tags/v$VER" > /dev/null && fail "tag v$VER already exists"

OLD=$(head -n1 VERSION)
debver() { echo "$1" | sed -E 's/-(alpha|beta|rc)\.?/~\1/'; }  # 2.1.0-beta.1 < 2.1.0-rc.1 < 2.1.0
dpkg --compare-versions "$(debver "$VER")" gt "$(debver "$OLD")" \
    || fail "version must go up from $OLD (apt only upgrades to newer versions)"

echo "$VER" > VERSION
git commit -q -m "Version $VER" VERSION
git tag -a "v$VER" --cleanup=verbatim -F "$NOTES"
git push -q origin main "v$VER"

echo "Pushed v$VER. GitHub is now building and publishing it:"
echo "  https://github.com/Squeeb-Software/webmaker98/actions"
