# Building Billy Frontier for iOS, iPadOS and tvOS

## Prerequisites

- **macOS** with **Xcode 15+** (iOS and tvOS SDKs)
- **CMake 3.21+** (`brew install cmake`)
- The source submodules: `git submodule update --init --recursive`
  (`extern/SDL3`, `extern/Pomme` and `extern/gl4es`)

Run every command below from the repository root (the directory containing
`build_ios.sh` and `CMakeLists.txt`), not from `iOSBuild/`.

## Quick build

```bash
./build_ios.sh simulator
```

```bash
./build_ios.sh device
```

```bash
./build_tvos.sh simulator
```

```bash
./build_tvos.sh device
```

The simulator build targets the host Mac's architecture. Set `IOS_SIM_ARCHS="x86_64;arm64"`
(or `TVOS_SIM_ARCHS`) for a universal simulator app, and `IOS_DEPLOYMENT_TARGET` /
`TVOS_DEPLOYMENT_TARGET` to change the minimum OS version (default 13.0).

> **Note:** Installing a directly signed device build requires an Apple Developer account
> and a valid provisioning profile.

To produce an unsigned device package for later re-signing with Xcode, AltStore or
Sideloadly, no developer certificate is required:

```bash
CODE_SIGNING_ALLOWED=NO PACKAGE=1 ./build_ios.sh device
```

```bash
CODE_SIGNING_ALLOWED=NO PACKAGE=1 ./build_tvos.sh device
```

These emit a clearly labeled `BillyFrontier-<version>-ios-unsigned.ipa` (or
`-tvos-unsigned.zip`) plus a matching `-dSYM.zip` for symbolicating crash reports. The
packages are not directly installable until they have been signed for the destination
device.

Both scripts check the finished bundle before they report success: the game data, the
touch-control sprites and the license files must be inside it, it must link Apple's
`OpenGLES.framework`, and the release build must carry a non-empty dSYM.

## Manual build steps

### 1. Configure CMake

```bash
# iOS Simulator
cmake -G Xcode -S . -B build-ios-simulator \
    -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_OSX_SYSROOT=iphonesimulator \
    -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
    -DBUILD_SDL_FROM_SOURCE=ON \
    -DSDL_STATIC=ON \
    -DSDL_SHARED=OFF \
    -DBUILD_TESTING=OFF
```

```bash
# iOS device
cmake -G Xcode -S . -B build-ios-device \
    -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_OSX_SYSROOT=iphoneos \
    -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
    -DBUILD_SDL_FROM_SOURCE=ON \
    -DSDL_STATIC=ON \
    -DSDL_SHARED=OFF \
    -DBUILD_TESTING=OFF
```

For tvOS use `-DCMAKE_SYSTEM_NAME=tvOS` with `-DCMAKE_OSX_SYSROOT=appletvsimulator` or
`appletvos`. The mobile renderer (`BF_USE_GL4ES`) is switched on automatically for these
system names.

### 2. Build with Xcode

```bash
cmake --build build-ios-simulator --config Release
```

Or open the generated project in Xcode:

```bash
open build-ios-simulator/BillyFrontier.xcodeproj
```

### 3. Run in the Simulator

```bash
xcrun simctl boot 'iPhone 15 Pro'
```

```bash
xcrun simctl install booted build-ios-simulator/Release-iphonesimulator/BillyFrontier.app
```

```bash
xcrun simctl launch booted io.jor.billyfrontier
```

## Icons

The app icons are generated from the game's artwork by `tools/generate_platform_icons.py`
(requires Pillow) and committed:

| Platform | Location |
|----------|----------|
| iOS | `iOSBuild/BillyFrontier/Assets.xcassets/AppIcon.appiconset/Icon-1024.png` (Xcode derives the other sizes) |
| tvOS | `tvOSBuild/BillyFrontier/Assets.xcassets/` (layered App Icon and Top Shelf images) |

## Rendering

Billy Frontier's renderer is fixed-function desktop OpenGL. On iOS and tvOS it runs
unchanged through [gl4es](https://github.com/jm2/gl4es), which is built from the
`extern/gl4es` submodule and translates those calls to OpenGL ES 2.0 on Apple's
`OpenGLES.framework`. SDL is built with its OpenGL ES (UIKit) backend and without Metal.

You can exercise the same gl4es path on Linux without a device:

```bash
cmake -S . -B build-gl4es -DBF_GL4ES_DESKTOP=ON
```

```bash
cmake --build build-gl4es
```

```bash
python3 Tests/StartupSmokeTests.py build-gl4es/BillyFrontier
```

This needs the system's OpenGL ES 2 and EGL libraries (`libgles2` and `libegl1` on
Debian and Ubuntu).

## Controls

On iPhone and iPad the game shows touch buttons as soon as you touch the screen; tapping
anywhere aims and shoots. Keyboards, mice and MFi/Xbox/PlayStation controllers also work
and hide the touch buttons until the next touch. On Apple TV, use a game controller or the
Siri Remote. The touch buttons' visibility, opacity and size are under
Settings in the main menu.

## Troubleshooting

### "No signing certificate" error

- Open Xcode, go to Signing & Capabilities
- Select your development team
- For testing, enable "Automatically manage signing"

### Simulator build fails on an Intel or Apple silicon Mac

- The scripts build for the host architecture by default. Set
  `IOS_SIM_ARCHS="x86_64;arm64"` if you need both.
