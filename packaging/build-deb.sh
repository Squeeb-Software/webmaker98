#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Libre Life
# Builds dist/webmaker98_<version>_<arch>.deb for this computer's architecture   (run from anywhere)
#
# Needs: cmake, g++, pkg-config, dpkg-dev and the -dev packages listed in README.md.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(head -n1 "$ROOT/VERSION")"
DEBVER="$(echo "$VERSION" | sed -E 's/-(alpha|beta|rc)\.?/~\1/')"   # 2.1.0-beta.1 -> 2.1.0~beta1
ARCH="$(dpkg --print-architecture)"
BUILD="$ROOT/build/deb-cmake"
PKG="$ROOT/build/webmaker98_${DEBVER}_${ARCH}"

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$BUILD" -j"$(nproc)"
rm -rf "$PKG"
DESTDIR="$PKG" cmake --install "$BUILD" --strip
"$PKG/usr/bin/webmaker98" --version

mkdir -p "$PKG/DEBIAN" "$PKG/usr/share/doc/webmaker98"
cat > "$PKG/usr/share/doc/webmaker98/copyright" <<'COPY'
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: webmaker98
Source: https://github.com/Squeeb-Software/webmaker98

Files: *
Copyright: 2026 Libre Life <me@librelife.org>
License: GPL-3+
 This program is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
 .
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 .
 On Debian systems, the complete text of the GNU General Public
 License version 3 can be found in "/usr/share/common-licenses/GPL-3".
COPY

# the shared libraries the program links to, as package dependencies
SHLIB="$ROOT/build/deb-shlibdeps"
rm -rf "$SHLIB"
mkdir -p "$SHLIB/debian"
printf 'Source: webmaker98\n\nPackage: webmaker98\nArchitecture: any\n' > "$SHLIB/debian/control"
DEPENDS="$(cd "$SHLIB" && dpkg-shlibdeps -O "$PKG/usr/bin/webmaker98" | sed -n 's/^shlibs:Depends=//p')"
[ -n "$DEPENDS" ] || { echo "dpkg-shlibdeps found no dependencies" >&2; exit 1; }

# standard permissions: dirs 755, files 644, the program 755
find "$PKG" -type d -exec chmod 755 {} +
find "$PKG" -type f -exec chmod 644 {} +
chmod 755 "$PKG/usr/bin/webmaker98"

SIZE="$(du -sk "$PKG/usr" | cut -f1)"
cat > "$PKG/DEBIAN/control" <<CTRL
Package: webmaker98
Version: $DEBVER
Section: web
Priority: optional
Architecture: $ARCH
Depends: $DEPENDS
Recommends: xdg-utils, hunspell, hunspell-en-us | hunspell-dictionary
Installed-Size: $SIZE
Maintainer: Libre Life <me@librelife.org>
Homepage: https://github.com/Squeeb-Software/webmaker98
Description: drag-and-drop retro 90s homepage builder
 WebMaker 98 builds old-school Web 1.0 web sites without any coding.
 Drag headings, marquees, blinking text, animated clip art, hit counters,
 88x31 badges and tiled backgrounds onto a page, then export plain HTML
 ready to upload anywhere. Includes GifCities GIF search and Texture
 Station backgrounds, layers, zoom and a personal picture library.
CTRL

mkdir -p "$ROOT/dist"
dpkg-deb --root-owner-group --build "$PKG" "$ROOT/dist/webmaker98_${DEBVER}_${ARCH}.deb"
