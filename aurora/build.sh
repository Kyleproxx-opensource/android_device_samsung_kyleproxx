#!/bin/bash
#
# Copyright (C) 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#
# build.sh <apk>: builds the latest release of Aurora Store from its source, as an unsigned apk.
# Nothing happens when <apk> is up to date, and without a network the last one stays in use.
#
#   AURORA_VERSION=4.8.4   builds this version instead of the latest
#   AURORA_DIR=<folder>    for the source and the tools, ~/.cache/aurora-build otherwise
#
# build.sh --licenses asks for the terms of the Android SDK, which have to be accepted once.
#
# Aurora Store needs newer tools than this Android has: they only live in AURORA_DIR.

set -e -o pipefail

SOURCE=https://gitlab.com/AuroraOSS/AuroraStore.git
JDK=https://api.adoptium.net/v3/binary/latest/21/ga/linux/x64/jdk/hotspot/normal/eclipse

DIR=${AURORA_DIR:-$HOME/.cache/aurora-build}
mkdir -p "$DIR"
say() { echo "Aurora Store: $*" >&2; }

# The settings of the Android build are not meant for Gradle
unset JAVA_TOOL_OPTIONS _JAVA_OPTIONS CLASSPATH ANDROID_PRODUCT_OUT OUT_DIR MAKEFLAGS MFLAGS MAKELEVEL
export JAVA_HOME=$DIR/jdk ANDROID_HOME=$DIR/sdk GRADLE_USER_HOME=$DIR/gradle
export ANDROID_USER_HOME=$DIR/android PATH=$DIR/jdk/bin:/usr/local/bin:/usr/bin:/bin

get() { curl -fsSL --retry 3 --connect-timeout 20 "$@"; }

tools() {
    if [ ! -x "$DIR/jdk/bin/javac" ]; then
        say "getting Java 21"
        rm -rf "$DIR/jdk" "$DIR/jdk.new"
        mkdir "$DIR/jdk.new"
        get "$JDK" | tar -xz --strip-components=1 -C "$DIR/jdk.new"
        mv "$DIR/jdk.new" "$DIR/jdk"
    fi
}

if [ "$1" = --licenses ]; then
    echo "The Android SDK comes with these terms: https://developer.android.com/studio/terms"
    read -r -p "Do you accept them? (y/N) " answer
    [ "$answer" = y ] || exit 1
    # Gradle downloads the parts of the SDK it needs when it finds the sums of the accepted terms
    mkdir -p "$ANDROID_HOME/licenses"
    printf '\n%s' 8933bad161af4178b1185d1a37fbf41ea5269c55 d56f5187479451eabf01fb78af6dfcb131a6481e \
            24333f8a63b6825ea9c5514f83c2829b004d1fee > "$ANDROID_HOME/licenses/android-sdk-license"
    exit 0
fi

APK=$1
[ -n "$APK" ] || { say "usage: build.sh <apk>"; exit 1; }

# One build at a time
exec 9> "$DIR/lock"
flock 9

version=$AURORA_VERSION
if [ -z "$version" ]; then
    version=$(timeout 60 git ls-remote --tags --refs $SOURCE 2>/dev/null | sed 's/.*refs\/tags\///' |
            grep -E '^[0-9]+(\.[0-9]+)+$' | sort -V | tail -1) || true
fi
last=$(cat "$DIR/version" 2>/dev/null || true)
if [ -z "$version" ]; then
    [ -s "$DIR/aurora.apk" ] || { say "can't reach $SOURCE"; exit 1; }
    say "can't look for a new version, using $last"
    version=$last
fi

if [ "$version" != "$last" ] || [ ! -s "$DIR/aurora.apk" ]; then
    tools
    if [ ! -s "$ANDROID_HOME/licenses/android-sdk-license" ]; then
        say "accept the terms of the Android SDK first: $0 --licenses"
        exit 1
    fi
    say "building $version"
    rm -rf "$DIR/src"
    git clone -q --depth 1 -b "$version" $SOURCE "$DIR/src" 2> "$DIR/build.log" ||
            { cat "$DIR/build.log" >&2; exit 1; }
    if ! (cd "$DIR/src" && ./gradlew --no-daemon --console=plain -q \
            :app:assemblePreloadRelease) < /dev/null > "$DIR/build.log" 2>&1; then
        tail -40 "$DIR/build.log" >&2
        say "$version could not be built, see $DIR/build.log"
        exit 1
    fi
    cp "$DIR"/src/app/build/outputs/apk/preload/release/*.apk "$DIR/aurora.new"
    mv "$DIR/aurora.new" "$DIR/aurora.apk"
    echo "$version" > "$DIR/version"
fi

mkdir -p "$(dirname "$APK")"
cmp -s "$DIR/aurora.apk" "$APK" || cp "$DIR/aurora.apk" "$APK"
say "$version"
