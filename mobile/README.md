# Build your game

On macOS, install the tools below and double-click **Build.command** in this folder. An iOS export opens in Xcode. An Android export builds a debug APK and reveals it in Finder. Give players the signed application. Keep this source project and any server files private.

Install CMake 3.21+, Qt for macOS and the target Qt kit (6.5 or later). The helper looks under `~/Qt` for the latest installed version with both kits. To choose a specific version, run the following from this directory in Terminal. Add `RPG_NO_OPEN=1` before the command to skip opening Xcode or Finder.

```sh
export QT_ROOT="$HOME/Qt/6.10.2"
./Build.command
```

The app embeds `Game.rpgw` and the generated `Scripts.json`. Export again from the editor to change the game, scripts or touchscreen settings. Replace `Icon.png` with an opaque 1024 × 1024 PNG to customize the app icon.

## iPhone and iPad

Install Xcode, the iOS SDK and [Qt for iOS](https://doc.qt.io/qt-6/ios.html). To generate the project manually, run these commands.

```sh
"$QT_ROOT/ios/bin/qt-cmake" -S . -B build-ios -G Xcode -DQT_HOST_PATH="$QT_ROOT/macos"
open build-ios/RPGPlayer.xcodeproj
```

Select the **RPGPlayer** target. Under **Signing & Capabilities**, select your team and verify the bundle identifier. Choose your device and click **Run**. Use **Product → Archive** for distribution.

## Android

Install Ninja, JDK 17 or 21, the Android SDK and the NDK version [supported by your Qt kit](https://doc.qt.io/qt-6/android-getting-started.html). The helper checks `ANDROID_SDK_ROOT`, `ANDROID_HOME` and `~/Library/Android/sdk`. It selects the newest NDK in the SDK's `ndk/` folder unless you set `ANDROID_NDK_ROOT`. Set `JAVA_HOME` to select a compatible JDK. These instructions target ARM64 phones and tablets.

Online games also need [OpenSSL for Android](https://doc.qt.io/qt-6/android-openssl-support.html) for HTTPS login. Set `OPENSSL_DIR` to the ARM64 directory containing `libcrypto_3.so` and `libssl_3.so`. For offline games leave it unset.

To build manually, set `ANDROID_SDK_ROOT` and `ANDROID_NDK_ROOT` to their absolute paths, then run these commands.

```sh
"$QT_ROOT/android_arm64_v8a/bin/qt-cmake" -S . -B build-android -G Ninja \
    -DQT_HOST_PATH="$QT_ROOT/macos" \
    -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
    -DRPG_ANDROID_OPENSSL_DIR="${OPENSSL_DIR:-}" -DCMAKE_BUILD_TYPE=Debug
cmake --build build-android --target apk
```

Use the APK path printed by the build to install on a test device. For distribution, configure a separate build directory with `-DCMAKE_BUILD_TYPE=Release`, [configure signing](https://doc.qt.io/qt-6/android-building-projects-from-commandline.html) and build the `aab` or `apk` target. Keep signing keys outside the project.

## Before release

Use a unique app identifier and a stable signing identity. Increase `-DRPG_BUILD_NUMBER=2` for each update. Test the controls and login on a device. For online games, use a reachable game server and a trusted HTTPS account service. A device's loopback address points to the device itself.

For a desktop preview with the mobile layout, run `cmake -S . -B preview -DRPG_MOBILE_PREVIEW=ON` with desktop Qt available, then `cmake --build preview` and launch the resulting RPGPlayer.
