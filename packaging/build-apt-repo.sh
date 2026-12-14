#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a signed APT repository (the kind `apt` reads) for WebMaker 98.
#
#   packaging/build-apt-repo.sh <folder with webmaker98_*.deb files> <output folder>
#
# Signing uses the secret key with fingerprint $APT_KEY_ID from the current GNUPGHOME
# (if APT_KEY_ID is not set, the only secret key there is used).
# The output folder is what GitHub Pages serves at https://squeeb-software.github.io/webmaker98/
set -eu

DEBS=$(cd "$1" && pwd)
OUT=$2
HERE=$(cd "$(dirname "$0")" && pwd)
SUITE=stable
# 2.0 and later are built for amd64 and arm64. The 1.x packages (Python, "all" architecture) stay
# in the repository, so computers of other kinds keep getting the newest 1.x. Older apt versions only
# look in the folder for their own architecture, so each folder lists its own packages and the
# "all" ones.
ARCHS="amd64 arm64 armhf i386 ppc64el riscv64 s390x"

if [ -z "${APT_KEY_ID:-}" ]; then
    APT_KEY_ID=$(gpg --batch --with-colons --list-secret-keys | awk -F: '$1 == "fpr" {print $10; exit}')
fi
[ -n "$APT_KEY_ID" ] || { echo "No signing key found (set GNUPGHOME / APT_KEY_ID)" >&2; exit 1; }

set -- "$DEBS"/webmaker98_*.deb
[ -e "$1" ] || { echo "No webmaker98_*.deb files in $DEBS" >&2; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT/pool/main/w/webmaker98"
cp "$@" "$OUT/pool/main/w/webmaker98/"
cd "$OUT"

for a in $ARCHS all; do
    d="dists/$SUITE/main/binary-$a"
    mkdir -p "$d"
    apt-ftparchive --arch "$a" packages pool > "$d/Packages"
    gzip -9nk "$d/Packages"
done

apt-ftparchive \
    -o APT::FTPArchive::Release::Origin="WebMaker 98" \
    -o APT::FTPArchive::Release::Label="WebMaker 98" \
    -o APT::FTPArchive::Release::Suite="$SUITE" \
    -o APT::FTPArchive::Release::Codename="$SUITE" \
    -o APT::FTPArchive::Release::Architectures="$ARCHS all" \
    -o APT::FTPArchive::Release::Components="main" \
    -o APT::FTPArchive::Release::Description="WebMaker 98 - drag-and-drop retro homepage builder" \
    release "dists/$SUITE" > Release.tmp
mv Release.tmp "dists/$SUITE/Release"

gpg --batch --yes --local-user "$APT_KEY_ID" --digest-algo SHA512 --clearsign \
    -o "dists/$SUITE/InRelease" "dists/$SUITE/Release"
gpg --batch --yes --local-user "$APT_KEY_ID" --digest-algo SHA512 --armor --detach-sign \
    -o "dists/$SUITE/Release.gpg" "dists/$SUITE/Release"

# the public key people install once
gpg --batch --export "$APT_KEY_ID" > webmaker98.gpg
gpg --batch --armor --export "$APT_KEY_ID" > webmaker98.asc

# landing page with the setup steps
FPR=$(gpg --batch --with-colons --fingerprint "$APT_KEY_ID" | awk -F: '$1 == "fpr" {print $10; exit}')
LATEST=$(ls pool/main/w/webmaker98/ | sed -E 's/^webmaker98_(.*)_[a-z0-9]+\.deb$/\1/' | sort -V | tail -1)
sed -e "s/@FINGERPRINT@/$FPR/g" -e "s/@VERSION@/$LATEST/g" "$HERE/apt-site/index.html" > index.html
touch .nojekyll

echo "APT repository built in $OUT (latest: $LATEST, key $FPR)"
