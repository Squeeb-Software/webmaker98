#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Libre Life
# Builds WebMaker 98 if needed, then runs it:  ./webmaker98.sh [site.wm98]
set -e
HERE="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
BUILD="$HERE/build/cmake"
if [ ! -f "$BUILD/CMakeCache.txt" ]; then
    cmake -S "$HERE" -B "$BUILD" -DCMAKE_BUILD_TYPE=RelWithDebInfo > /dev/null
fi
cmake --build "$BUILD" -j"$(nproc)" > /dev/null
exec "$BUILD/webmaker98" "$@"
