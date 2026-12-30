# Billy Frontier Changelog

- **1.1.2 (NOT RELEASED YET)**

    - New Android, iOS/iPadOS and tvOS versions. The game's OpenGL renderer runs on OpenGL ES 2.0 through gl4es on these platforms.
    - Touch controls for phones, tablets and desktop touchscreens. Brushed-steel on-screen buttons appear when you touch the screen and hide again when you use a mouse, keyboard or gamepad. Each mode has its own layout: arrow keys for duels, turn and duck buttons for shootouts, move and jump buttons for stampedes, and a pause button everywhere. Tap anywhere to aim and shoot.
    - New settings for touch buttons (auto or off), their opacity and their size. With the buttons off, taps still aim, shoot and pick menu items.
    - Menus, the mission board and the high score entry can be driven entirely by touch, gamepad or keyboard: selections snap between items, and a gamepad stick moves the pointer in shooting modes.
    - The game pauses when it moves to the background on mobile, and the Android back button pauses or backs out of menus.
    - Apple TV stores save data where tvOS will not purge it.
    - Updated to SDL 3. SDL, Pomme and gl4es are now built from pinned source submodules on every platform.
    - Linux: new .deb, .rpm, Arch and Flatpak packages alongside the AppImage.
    - Preferences use a new layout for the touch settings; older preference files reset to defaults.
    - Developers: `--smoke-test-frames N`, `--smoke-test-area 0-11` and `--smoke-test-touch` run the game unattended for a fixed number of frames, optionally straight into one area with the touch overlay shown. `Tests/StartupSmokeTests.py` drives them headlessly in CI, and `-DBF_GL4ES_DESKTOP=ON` builds the Linux version on gl4es to check the mobile renderer without a device.
    - **NOTE:** The Mac version now requires macOS 10.13.

- **1.1.1 (September 6, 2023)**
    - Improved rotation controls in shootout mode. Turning by slamming the mouse cursor to the edges of the screen feels much smoother now. You can also use the mouse wheel or horizontal trackpad scrolling to turn.
    - New settings to adjust mouse wheel scrolling speed and direction.
    - Fix minor graphical artifacts with smoke and flame effects.
    - macOS: Fixed right edge scrolling in shootouts on Retina displays (thanks, @tobiasjordan!)
    - Update SDL to 2.28.3.

- **1.1.0 (September 29, 2022)**
    - Initial playable release of the modern source port
    - Widescreen support

---

- **1.0.4 (November 22, 2007)**: Last official release for PowerPC Macs

- **1.0**: Initial release
