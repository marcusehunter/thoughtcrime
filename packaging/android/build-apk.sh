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
