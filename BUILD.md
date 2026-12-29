# How to build Billy Frontier

## The easy way: build.py (automated build script)

`build.py` can configure, build, and package the game from a fresh clone in a single command. It works on macOS, Windows, and Linux with Git, Python 3, CMake, and suitable C and C++ compilers installed.

```
git clone --recurse-submodules https://github.com/jm2/BillyFrontier.git
cd BillyFrontier
python3 build.py
```

With no step flags, `build.py` runs the complete pipeline, including packaging (an AppImage on Linux, a .dmg on macOS, a .zip on Windows). To stop after compiling the executable, run:

```
python3 build.py --dependencies --configure --build
```

On Linux, `--deb` or `--rpm` packages the game as a native package instead of an AppImage.

On Windows, `build.py` lets CMake pick the newest Visual Studio installed. To choose one, pass its generator, e.g. `-G "Visual Studio 17 2022"`, or `-G "Visual Studio 18 2026"` (that one needs CMake 4.2+).

If you already cloned without `--recurse-submodules`, populate the pinned source dependencies with:

```
git submodule update --init --recursive
```

The repository pins SDL3, Pomme and gl4es as submodules. The default build compiles the pinned `extern/SDL3` checkout on every platform, so it does not silently select a different system SDL release. gl4es is only compiled into the Android, iOS and tvOS builds (see below). When updating a gitlink, review the dependency's license files and keep `THIRD-PARTY-LICENSES.md` in sync.

If you want to build the game **manually** instead, the rest of this document describes how to do just that on each of the big 3 desktop operating systems.

## How to build the game manually on macOS

1. Install the prerequisites:
    - Xcode (preferably the latest version)
    - [CMake](https://formulae.brew.sh/formula/cmake) 3.21+ (installing via Homebrew is recommended)
1. Clone the repo **recursively**:
    ```
    git clone --recurse-submodules https://github.com/jm2/BillyFrontier.git
    cd BillyFrontier
    ```
1. Prep the Xcode project:
    ```
    cmake -G Xcode -S . -B build
    ```
1. Now you can open `build/BillyFrontier.xcodeproj` in Xcode, or you can just go ahead and build the game:
    ```
    cmake --build build --config RelWithDebInfo
    ```
1. The game gets built in `build/RelWithDebInfo/BillyFrontier.app`. Enjoy!

## How to build the game manually on Windows

1. Install the prerequisites:
    - Visual Studio 2026 with the C++ toolchain (Visual Studio 2022 also works: pass `-G "Visual Studio 17 2022"` instead)
    - [CMake](https://cmake.org/download/) 4.2+ (needed for the Visual Studio 2026 generator)
1. Clone the repo **recursively**:
    ```
    git clone --recurse-submodules https://github.com/jm2/BillyFrontier.git
    cd BillyFrontier
    ```
1. Prep the Visual Studio solution:
    ```
    cmake -G "Visual Studio 18 2026" -A x64 -S . -B build
    ```
1. Now you can open the solution in `build` with Visual Studio, or you can just go ahead and build the game:
    ```
    cmake --build build --config Release
    ```
1. The game gets built in `build/Release/BillyFrontier.exe`. Enjoy!

## How to build the game manually on Linux et al.

1. Install the prerequisites from your package manager:
    - C17 and C++20 compilers
    - CMake 3.21+
    - `pkg-config`
    - OpenGL development libraries (e.g. "libgl1-mesa-dev" on Ubuntu)
    - SDL's optional backend development packages (X11, Wayland, ALSA, PulseAudio, ...): see `.github/workflows/FullCompileCheck.yml` for the Ubuntu list
1. Clone the repo **recursively**:
    ```
    git clone --recurse-submodules https://github.com/jm2/BillyFrontier.git
    cd BillyFrontier
    ```
1. Build the game:
    ```
    cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
    cmake --build build
    ```
    SDL3 is built from the `extern/SDL3` submodule by default. Distribution packagers can
    opt into an installed SDL with `-DBUILD_SDL_FROM_SOURCE=OFF`; the installed package
    must provide a compatible `SDL3Config.cmake`.
    If you'd like to enable runtime sanitizers, append `-DSANITIZE=1` to the **first** `cmake` call above.
1. The game gets built in `build/BillyFrontier`. Enjoy!

## How to build for mobile (iOS / tvOS / Android)

The mobile/TV builds are produced by dedicated scripts (they are **not** part of `build.py`). They target **sideloading / GitHub Releases**, not the App Store or Google Play. Every platform builds the same pinned `extern/SDL3` checkout.

The game's renderer is fixed-function desktop OpenGL. On Android, iOS and tvOS it runs on OpenGL ES 2.0 through [gl4es](https://github.com/jm2/gl4es), built from the `extern/gl4es` submodule; desktop builds keep using the system's OpenGL. CMake turns this on automatically (`BF_USE_GL4ES`) for those platforms, along with the touch-first defaults (`BF_MOBILE`).

### iOS / tvOS (macOS with Xcode 15+ required)

```
./build_ios.sh  simulator    # or: device
./build_tvos.sh simulator    # or: device
```

A device build can be packaged as a sideloadable **unsigned** artifact:

```
PACKAGE=1 CODE_SIGNING_ALLOWED=NO ./build_ios.sh  device   # -> BillyFrontier-<ver>-ios-unsigned.ipa (+ -ios-dSYM.zip)
PACKAGE=1 CODE_SIGNING_ALLOWED=NO ./build_tvos.sh device   # -> BillyFrontier-<ver>-tvos-unsigned.zip (+ -tvos-dSYM.zip)
```

The unsigned `.ipa` / `.app` must be re-signed (AltStore / Sideloadly, or your own Apple ID in Xcode) before it will install on hardware. Both apps link Apple's `OpenGLES.framework`. See [iOSBuild/README.md](iOSBuild/README.md) for the full walkthrough, manual CMake steps, and troubleshooting.

### Android (Android SDK + NDK 29.0.14206865 required)

```
./build_android.sh           # builds x86_64 + arm64-v8a, then assembles a debug APK
./build_android.sh run       # also installs + launches on a connected device/emulator
```

`JAVA_HOME`, `ANDROID_HOME`, and the pinned NDK are auto-detected from a standard Android Studio install; set them explicitly if the build can't find them. Both wrappers require Ninja and share the same CMake generator, so switching shells preserves compatible incremental builds. Windows users can run `build_android.ps1`, which enforces the same SDK/NDK and staging rules. Environment knobs: `ABIS="arm64-v8a"` limits which supported ABIs are built, `GRADLE_TASK=assembleRelease` selects a different Gradle assembly task, and `SKIP_GRADLE=1` provides a local native-only compile check. Pull-request CI assembles and lints both arm64-v8a Debug and x86_64 Release APKs.

The game data ships inside the APK and is unpacked into app-private storage on first launch (and again whenever its content changes); the build stages a manifest and content hash for that check.

### Checking the mobile renderer on Linux

`-DBF_GL4ES_DESKTOP=ON` builds the Linux game on gl4es + OpenGL ES 2, the same rendering path as the mobile ports, so renderer changes can be checked without a device. It needs the system's OpenGL ES 2 and EGL runtime libraries (`libgles2` and `libegl1` on Debian/Ubuntu). This build is for testing only.

```
cmake -S . -B build-gl4es -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBF_GL4ES_DESKTOP=ON
cmake --build build-gl4es
```

## Touch controls

Touch controls are part of every build, including desktop: on a Windows, Linux or macOS machine with a touchscreen, the on-screen buttons appear on the first touch, exactly as on a phone, and hide again when the mouse, keyboard or a gamepad is used. Settings in the main menu choose whether the buttons appear (auto or off), their opacity and their size. Pens, touchpads and controller touchpads never count as touchscreen input.

The button art in `Data/Sprites/touch/` is generated by `tools/generate_touch_sprites.py` (requires Pillow), and `Tests/TouchSpriteTests.py` checks that it matches the sprite list in the code. The platform icons are generated by `tools/generate_platform_icons.py`.

## Tests

`ctest --test-dir build` runs the unit and repository tests (touch-control layout and input handling, Android asset staging and build wrappers, the release publisher, version metadata, and the touch sprites).

### Startup smoke tests

On Linux, `python3 Tests/StartupSmokeTests.py <path-to-BillyFrontier>` boots the real game with SDL's offscreen video and dummy audio backends (it needs an EGL driver such as Mesa's, but no display). It plays the title screens and then each of the 12 areas, the four kinds of area again with the touch overlay shown, and checks that every run presents its frames without a GL error, a fatal alert or a sanitizer report, exits cleanly, and writes no preferences. It also checks that invalid options are rejected.

The game options behind it are for developers:

| Option | Effect |
|--------|--------|
| `--smoke-test-frames N` | Quit cleanly after N presented frames (1–100000). Any GL error, fatal alert or uncaught exception makes the game exit with status 1 instead of showing a dialog, and preferences are not saved. |
| `--smoke-test-area N` | Skip the titles, menus and mission board and play area N directly: 0 to 11, in the mission board's order (even numbers are duels). Requires `--smoke-test-frames`. |
| `--smoke-test-touch` | Keep the touch overlay visible without a finger on the screen. Requires `--smoke-test-frames`. |

CI runs the smoke tests on the desktop OpenGL build, again with ASan/UBSan, and on a `BF_GL4ES_DESKTOP` build. Leak detection remains enabled in the unit suite, but is disabled for the rendering smoke because Mesa/EGL retains process-lifetime driver allocations after unload.

## CI release signing secrets

`.github/workflows/ReleaseBuilds.yml` starts production builds when a `vMAJOR.MINOR.PATCH` tag is pushed and requires the Android keystore secrets. The tag must match `version.properties`, and the newest `<release>` in `packaging/io.jor.billyfrontier.appdata.xml` must be that same version. Every build must succeed before a complete, checksummed artifact bundle is uploaded to a draft GitHub Release; publication happens only after downloading and verifying every draft asset. Failed builds or uploads leave no public incomplete release. Re-run the failed workflow to retry; already public releases are never overwritten. For macOS, it uses Developer-ID signing + notarization when all six Apple secrets are configured, and falls back to an ad-hoc-signed, un-notarized `-unsigned.dmg` disk image when none are set (the release notes disclose its ad-hoc signing and lack of notarization); a partial Apple secret set fails the release instead of silently downgrading. Manual workflow runs are smoke builds and label credential-dependent outputs as **unsigned**. The iOS and tvOS jobs intentionally emit unsigned sideload artifacts that must be re-signed before installation on hardware.

| Secret | Used for |
|--------|----------|
| `APPLE_CODE_SIGN_IDENTITY` | macOS `.app` / SDL codesigning identity |
| `APPLE_DEVELOPER_CERTIFICATE_P12_BASE64` / `…_PASSWORD` | macOS signing certificate (base64 `.p12` + password) |
| `APPLE_NOTARIZATION_USERNAME` / `…_PASSWORD` | macOS notarization (notarytool) |
| `APPLE_DEVELOPMENT_TEAM` | macOS notarization team ID |
| `ANDROID_SIGNING_KEY` | base64 Android release keystore |
| `ANDROID_KEY_ALIAS` / `ANDROID_KEYSTORE_PASSWORD` / `ANDROID_KEY_PASSWORD` | Android keystore alias + passwords |

### Cutting a release

1. Set `GAME_VERSION` in `version.properties`, and bump `ANDROID_VERSION_CODE` and `APPLE_BUILD_NUMBER`.
1. Give the version its date in `CHANGELOG.md`, and add a matching `<release>` entry at the top of the AppStream metainfo.
1. Commit those changes and push them, so the tag below points at them.
1. Push a `v<GAME_VERSION>` tag. The release workflow builds Windows (x64 and ARM64), macOS, Linux (AppImage, .deb, .rpm and Flatpak for x86_64 and aarch64, plus an Arch package), Android, iOS, tvOS and a source archive that includes the submodules, then publishes them together.

## Licensing packaged builds

Distributions must include both [LICENSE.md](LICENSE.md) and [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md). The latter contains the notices for the pinned SDL3, Pomme and gl4es sources and for directly vendored support code and data. A system-provided SDL package remains subject to that package’s own license-distribution rules.
