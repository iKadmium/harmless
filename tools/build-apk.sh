#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# build-apk.sh: package tools/probe as an APK, signed with a debug key.
#
#   tools/build-apk.sh [Debug|RelWithDebInfo]
#
# Build the android-arm64 preset first. Writes
# build/android-arm64/probe-<configuration>.apk. Run it in the dev container,
# after .devcontainer/fetch-android-sdk.sh.
#
# Calls the SDK's tools directly: SDL's Java code has no dependencies, so
# there is nothing here that needs Gradle.

set -eu

die() {
    echo "build-apk: $*" >&2
    exit 1
}

cd "$(dirname "$0")/.."
config=${1:-Debug}
build=build/android-arm64
app=tools/probe/android
lib=$build/tools/probe/$config/libmain.so
sdl_java=$build/_deps/sdl3-src/android-project/app/src/main/java
apk=$build/probe-$config.apk
min_sdk=29    # as ANDROID_PLATFORM in CMakePresets.json
target_sdk=36 # what the app is designed for; the platform it compiles against

sdk=${ANDROID_SDK_ROOT:-/opt/android-sdk}
platform=$sdk/platforms/android-$target_sdk/android.jar
[ -f "$platform" ] || die "no Android SDK in $sdk; see .devcontainer/fetch-android-sdk.sh"
tools=$(find "$sdk/build-tools" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -n 1)
[ -n "$tools" ] || die "no build-tools in $sdk"
[ -f "$lib" ] || die "no $lib; build the android-arm64 preset first"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT INT TERM
mkdir -p "$work/classes" "$work/apk/lib/arm64-v8a"

"$tools/aapt2" link -o "$work/base.apk" -I "$platform" --manifest "$app/AndroidManifest.xml" \
    --min-sdk-version $min_sdk --target-sdk-version $target_sdk --debug-mode

# -nowarn: the warnings are about SDL's code, not ours.
find "$sdl_java" "$app" -name '*.java' >"$work/sources"
javac -nowarn -Xlint:none -source 17 -target 17 -classpath "$platform" -d "$work/classes" \
    "@$work/sources"
find "$work/classes" -name '*.class' -exec "$tools/d8" --min-api $min_sdk --lib "$platform" \
    --output "$work/apk" {} +

"$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip --strip-unneeded \
    -o "$work/apk/lib/arm64-v8a/libmain.so" "$lib"

# The library is stored uncompressed and aligned to 16 KB, so that Android can
# map it straight from the APK on any page size.
(cd "$work/apk" && zip -q -0 -r ../base.apk lib && zip -q ../base.apk classes.dex)
"$tools/zipalign" -f -P 16 4 "$work/base.apk" "$work/aligned.apk"
"$tools/zipalign" -c -P 16 4 "$work/aligned.apk" || die "the APK is not aligned"

# Kept between builds: Android refuses to update an app signed by another key.
key=build/android-debug.keystore
if [ ! -f "$key" ]; then
    keytool -genkeypair -keystore "$key" -storepass android -keypass android -alias debug \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=HARMless debug" 2>/dev/null
fi
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --v4-signing-enabled false \
    --out "$apk" "$work/aligned.apk"
"$tools/apksigner" verify "$apk"
echo "built $apk ($(du -h "$apk" | cut -f1))"
