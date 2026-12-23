#!/bin/sh
# Copyright 2026 Timothy Place
# Build an unsigned local test APK with the installed platform tools.
set -eu
: "${ANDROID_HOME:?Set ANDROID_HOME to an installed SDK}"
output=${1:?Supply a fresh absolute output path for the unsigned APK}
case "$output" in
    /*.apk) ;;
    *) echo "Expected an absolute .apk path" >&2; exit 2 ;;
esac
if [ -e "$output" ]; then echo "Output already exists" >&2; exit 2; fi
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tools="$ANDROID_HOME/build-tools/${BUILD_TOOLS:-35.0.0}"
android="$ANDROID_HOME/platforms/android-35/android.jar"
kotlinc ../../bindings/generated/Mixer.kt Controller.kt TraceActivity.kt -jvm-target 1.8 \
    -classpath "$android" -include-runtime -d "$tmp/trace.jar"
"$tools/d8" --min-api 26 --lib "$android" --output "$tmp" "$tmp/trace.jar"
"$tools/aapt2" link --manifest AndroidManifest.xml -I "$android" -o "$tmp/app.apk"
(cd "$tmp" && zip -q app.apk classes*.dex)
"$tools/zipalign" 4 "$tmp/app.apk" "$output"
