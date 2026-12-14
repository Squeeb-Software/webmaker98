#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Libre Life
# Builds WebMaker 98 and installs it for you alone in ~/.local (no root needed),
# with a menu entry, an icon and .wm98 files opening in it.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD="$HERE/build/install-cmake"
cmake -S "$HERE" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build "$BUILD" -j"$(nproc)"
cmake --install "$BUILD" --strip
# ~/.local/bin isn't always on the PATH, so the menu entry names the program in full
sed -i "s|^Exec=webmaker98 |Exec=\"$HOME/.local/bin/webmaker98\" |" "$HOME/.local/share/applications/webmaker98.desktop"
# let the desktop find the new menu entry, icon and file type straight away
update-mime-database "$HOME/.local/share/mime" 2>/dev/null || true
update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
gtk-update-icon-cache -q -t "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
echo "Installed! Look for 'WebMaker 98' in your applications menu, or run $HOME/.local/bin/webmaker98"
