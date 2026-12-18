#!/bin/bash
# Double-click in Finder or run from Terminal with RPG_NO_OPEN=1.
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$PATH:/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin:$HOME/Qt/Tools/CMake/CMake.app/Contents/bin:$HOME/Qt/Tools/Ninja"

fail() {
    printf '\n%s\nSee Client/README.md for setup instructions.\n' "$1" >&2
    exit 1
}

if grep -Fxq 'set(RPG_PLATFORM ios)' GameConfig.cmake; then
    kit=ios
elif grep -Fxq 'set(RPG_PLATFORM android)' GameConfig.cmake; then
    kit=android_arm64_v8a
else
    fail "Missing or invalid mobile platform in GameConfig.cmake."
fi

if [[ -z ${QT_ROOT:-} ]]; then
    QT_ROOT=$(for root in "$HOME"/Qt/6.*; do
        if [[ -x "$root/$kit/bin/qt-cmake" && -d "$root/macos" ]]; then echo "$root"; fi
    done | sort -V | tail -n 1)
fi
[[ -n "$QT_ROOT" && -x "$QT_ROOT/$kit/bin/qt-cmake" && -d "$QT_ROOT/macos" ]] ||
    fail "Set QT_ROOT to the Qt version folder containing macos and $kit."
command -v cmake >/dev/null || fail "Install CMake 3.21 or later."
configure=("$QT_ROOT/$kit/bin/qt-cmake" -S . -DQT_HOST_PATH="$QT_ROOT/macos")

if [[ "$kit" == ios ]]; then
    "${configure[@]}" -B build-ios -G Xcode
    project="$PWD/build-ios/RPGPlayer.xcodeproj"
    [[ -d "$project" ]] || fail "Xcode project could not be located."
    printf '\nXcode project ready at %s\n' "$project"
    if [[ ${RPG_NO_OPEN:-0} != 1 ]]; then open -a Xcode "$project"; fi
    exit 0
fi

command -v ninja >/dev/null || fail "Install Ninja to build for Android."
export ANDROID_HOME=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-"$HOME/Library/Android/sdk"}}
export ANDROID_SDK_ROOT="$ANDROID_HOME"
[[ -d "$ANDROID_HOME/platforms" ]] || fail "Set ANDROID_HOME to the Android SDK directory."
ndk=${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-}}
if [[ -z "$ndk" ]]; then
    ndk=$(printf '%s\n' "$ANDROID_HOME"/ndk/*/build/cmake/android.toolchain.cmake | sort -V | tail -n 1)
    ndk=${ndk%/build/cmake/android.toolchain.cmake}
fi
[[ -f "$ndk/build/cmake/android.toolchain.cmake" ]] || fail "Set ANDROID_NDK_ROOT to an installed NDK."

for jdk in "${JAVA_HOME:-}" "$(/usr/libexec/java_home -F -v 17 2>/dev/null || true)" \
    "$(/usr/libexec/java_home -F -v 21 2>/dev/null || true)" \
    /opt/homebrew/opt/openjdk@{17,21}/libexec/openjdk.jdk/Contents/Home \
    "/Applications/Android Studio.app/Contents/jbr/Contents/Home"; do
    if [[ -x "$jdk/bin/javac" ]] && grep -Eq '^JAVA_VERSION="(17|21)[."]' "$jdk/release"; then
        export JAVA_HOME="$jdk" PATH="$jdk/bin:$PATH"
        break
    fi
    jdk=
done
[[ -n "$jdk" ]] || fail "Set JAVA_HOME to a JDK 17 or 21 installation."

ssl=${RPG_ANDROID_OPENSSL_DIR:-${OPENSSL_DIR:-}}
if grep -Fxq 'set(RPG_ONLINE ON)' GameConfig.cmake; then
    ssl=${ssl:-"$ANDROID_HOME/android_openssl/ssl_3/arm64-v8a"}
    [[ -f "$ssl/libcrypto_3.so" && -f "$ssl/libssl_3.so" ]] ||
        fail "Set OPENSSL_DIR to the ARM64 Android folder containing libcrypto_3.so and libssl_3.so."
fi
"${configure[@]}" -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DANDROID_SDK_ROOT="$ANDROID_HOME" -DANDROID_NDK_ROOT="$ndk" -DRPG_ANDROID_OPENSSL_DIR="$ssl"
cmake --build build-android --target apk
for apk in "$PWD"/build-android/android-build*/RPGPlayer.apk "$PWD"/build-android/android-build*/build/outputs/apk/debug/*.apk; do
    if [[ -f "$apk" ]]; then
        printf '\nDebug APK ready at %s\n' "$apk"
        if [[ ${RPG_NO_OPEN:-0} != 1 ]]; then open -R "$apk"; fi
        exit 0
    fi
done
fail "The build finished but the debug APK could not be located."
