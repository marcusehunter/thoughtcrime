#!/usr/bin/env bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
set -euo pipefail
export TZ=UTC LC_ALL=C
abi="$1"
sdk=/sdk
ndk="$sdk/ndk/27.2.12479018"
tools="$sdk/build-tools/35.0.0"
jar="$sdk/platforms/android-35/android.jar"
test -f "$ndk/build/cmake/android.toolchain.cmake"
test -f "$jar"
test -x "$tools/aapt2"
test -x "$tools/d8"
test -x "$tools/zipalign"

cmake -S /work -B /tmp/android-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-33 \
    -DANDROID_STL=c++_static -DTC_BUILD_UI=ON
cmake --build /tmp/android-build --target thoughtcrime_core thoughtcrime_ui SDL2
mkdir -p /tmp/classes /tmp/dex /tmp/apk
find /work/android/src /work/third_party/sdl2/android-project/app/src/main/java \
    -name '*.java' | LC_ALL=C sort > /tmp/java-sources
javac -encoding UTF-8 -source 8 -target 8 -classpath "$jar" \
    -d /tmp/classes @/tmp/java-sources
jar cf /tmp/classes.jar -C /tmp/classes .
"$tools/d8" --min-api 33 --lib "$jar" --output /tmp/dex /tmp/classes.jar
"$tools/aapt2" link -I "$jar" --manifest /work/android/AndroidManifest.xml \
    -o /tmp/base.apk
sdl=$(find /tmp/android-build -name libSDL2.so -print -quit)
test -n "$sdl"
python3 /work/packaging/android/assemble.py /tmp/base.apk /tmp/unaligned.apk \
    "$abi" "$sdl" /tmp/android-build/libthoughtcrime_core.so \
    /tmp/android-build/libthoughtcrime_ui.so
"$tools/zipalign" -f 4 /tmp/unaligned.apk /out/thoughtcrime-unsigned.apk

if [ -n "${TC_ANDROID_KEYSTORE:-}" ]; then
    test -x "$tools/apksigner"
    sign_opts=(--ks "$TC_ANDROID_KEYSTORE")
    if [ -n "${TC_ANDROID_KEY_ALIAS:-}" ]; then
        sign_opts+=(--ks-key-alias "$TC_ANDROID_KEY_ALIAS")
    fi
    if [ -n "${TC_ANDROID_KS_PASS:-}" ]; then
        sign_opts+=(--ks-pass "env:TC_ANDROID_KS_PASS")
    fi
    if [ -n "${TC_ANDROID_KEY_PASS:-}" ]; then
        sign_opts+=(--key-pass "env:TC_ANDROID_KEY_PASS")
    fi
    "$tools/apksigner" sign "${sign_opts[@]}" \
        --out /out/thoughtcrime-signed.apk \
        /out/thoughtcrime-unsigned.apk
    "$tools/apksigner" verify /out/thoughtcrime-signed.apk
fi
