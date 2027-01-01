#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Downloads the MSVC CRT and Windows SDK into /opt/xwin (a Docker volume), for
# cross-compiling Windows builds with clang-cl and lld-link.
#
# Microsoft's licence terms apply to these files, and you must accept them
# yourself: https://go.microsoft.com/fwlink/?LinkId=2086102
# They are never put in the image or the repository; do not redistribute them.
#
# Usage: .devcontainer/fetch-windows-sdk.sh --accept-license

set -eu

if [ "${1:-}" != "--accept-license" ]; then
    echo "Read the Microsoft licence terms linked in this script, then run:" >&2
    echo "  $0 --accept-license" >&2
    exit 2
fi

cache="${XDG_CACHE_HOME:-$HOME/.cache}/xwin"

xwin --accept-license --cache-dir "$cache" --arch x86_64,aarch64 \
    splat --output /opt/xwin
rm -rf "$cache"

echo "Windows SDK and CRT are in /opt/xwin (crt/ and sdk/)."
