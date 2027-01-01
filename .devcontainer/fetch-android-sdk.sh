#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# Downloads the two Android SDK packages that tools/build-apk.sh needs into
# /opt/android-sdk (a Docker volume). Building and testing the native code
# does not need them, only making an APK does.
#
# Google's licence terms apply to these files, and you must accept them
# yourself: https://developer.android.com/studio/terms
# They are never put in the image or the repository; do not redistribute them.
#
# Usage: .devcontainer/fetch-android-sdk.sh --accept-license

set -eu

if [ "${1:-}" != "--accept-license" ]; then
    echo "Read the Android SDK licence terms linked in this script, then run:" >&2
    echo "  $0 --accept-license" >&2
    exit 2
fi

sdk=/opt/android-sdk
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT INT TERM

# fetch <file> <sha1> <destination>: Google publishes SHA-1 sums for these, in
# https://dl.google.com/android/repository/repository2-3.xml
fetch() {
    curl -fsSL -o "$tmp/$1" "https://dl.google.com/android/repository/$1"
    echo "$2  $tmp/$1" | sha1sum -c -
    mkdir "$tmp/unpacked"
    unzip -q "$tmp/$1" -d "$tmp/unpacked"
    mkdir -p "$(dirname "$sdk/$3")"
    rm -rf "${sdk:?}/$3"
    mv "$tmp/unpacked"/* "$sdk/$3"
    rmdir "$tmp/unpacked"
}

fetch build-tools_r36.1_linux.zip 936a0d6bd5ae3e2118a7567dddbc95ff67ed46e9 build-tools/36.1.0
fetch platform-36_r02.zip 2c1a80dd4d9f7d0e6dd336ec603d9b5c55a6f576 platforms/android-36

echo "Android SDK packages are in $sdk."
