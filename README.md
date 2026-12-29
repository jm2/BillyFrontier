# Billy Frontier

This is a port of Pangea Software’s “cowboys in space” game **Billy Frontier** to modern operating systems.

**Download current builds for Windows, macOS, Linux, Android, iOS/iPadOS and Apple TV from this fork:** https://github.com/jm2/BillyFrontier/releases

![Billy Frontier Screenshot](screenshot.webp)

## About Billy Frontier

Billy Frontier is an arcade style action game with a “cowboys in space” theme. You get to fight in duels, shootouts and stampedes. It’s the kind of game you’ll want to pick up and play whenever you get that twitch to just shoot something and blow stuff up!

Billy Frontier was released for PowerPC Macs in 2003. This is a port of the game to modern operating systems.

## About this fork

This repository builds on [Iliyas Jorio’s modern source port](https://github.com/jorio/BillyFrontier). In addition to the desktop targets, this fork maintains Android, iOS/iPadOS and tvOS builds, with touch controls that also work on desktop touchscreens. The mobile builds run the game’s original OpenGL renderer on OpenGL ES 2.0 through [gl4es](https://github.com/jm2/gl4es). Mobile and TV builds are unsigned or sideload-only: they are published on this fork’s releases page, not in an app store.

### Controls

Shootout controls:
- **Shoot**: Left Mouse Button
- **Duck**: Right Mouse Button or `Ctrl` key
- **Turn**: either...
    - ...slam the cursor to the edge of the screen,
    - ...scroll the mouse wheel,
    - ...scroll horizontally on a trackpad, 
    - ...or, press the `A`/`D` or left/right keys.
- **Proceed** once all baddies are out: Middle Mouse Button or `⌘` key (Mac) or `Alt` key (Windows/Linux)

Stampede controls:
- **Turn**: `A`/`D` or left/right keys
- **Jump**: `Spacebar`

Duel controls:
- Match the reflex sequence using the arrow keys.
- To skip a duel, press `⌘`+`F10` (Mac) or `⊞`+`F10` (Windows/Linux)

Touch controls (phones, tablets and desktop touchscreens):
- Tap anywhere to aim and shoot; tap menu items to pick them.
- On-screen buttons appear on your first touch: **Duck** and **turn** arrows in shootouts, **move** and **Jump** in stampedes, the four arrows in duels, a **continue** button when a shootout is cleared, and **pause** in the corner.
- The buttons hide when you go back to a mouse, keyboard or gamepad. Their visibility, opacity and size are in the main menu’s Settings.

Gamepad controls:
- **Aim**: either stick moves the crosshair. **Shoot**: `A` or right trigger. **Duck**: `X` or left trigger. **Proceed**: `Y`.
- **Turn** in shootouts: shoulder buttons, d-pad, left stick, or push the crosshair against the side of the screen. **Move** in stampedes: left stick or d-pad. **Jump**: `A` or right trigger.
- **Duels**: left stick or d-pad. **Pause**: `Start` or `B`.

### More documentation

- [Original instruction manual](Instructions.pdf)
- [BUILD](BUILD.md) – How to build the game from source
- [CHANGELOG](CHANGELOG.md) – Billy Frontier version history
- [LICENSE](LICENSE.md) – Licensing info (see also below)
- [THIRD-PARTY LICENSES](THIRD-PARTY-LICENSES.md) – Notices for bundled libraries and data

### Legal info

Billy Frontier © 2003 Pangea Software, Inc. Billy Frontier is a trademark of Pangea Software, Inc. The [original modern port](https://github.com/jorio/BillyFrontier) was made and re-released by Iliyas Jorio with permission from Pangea Software, Inc.; this fork is a derivative of that port.

The game and port are licensed under [CC-BY-NC SA 4.0](LICENSE.md). Bundled third-party components retain their own licenses.

## More Pangea stuff!

Check out Iliyas Jorio’s ports of [Bugdom](https://github.com/jorio/Bugdom), [Cro-Mag Rally](https://github.com/jorio/CroMagRally), [Mighty Mike (Power Pete)](https://github.com/jorio/MightyMike), [Nanosaur](https://github.com/jorio/Nanosaur), and [Otto Matic](https://github.com/jorio/OttoMatic).

Those ports are free of charge. You can support Iliyas’s work at https://jorio.itch.io.
