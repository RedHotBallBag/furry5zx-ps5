<p align="center">
  <img src="sce_sys/icon0.png" width="180" alt="Furry5ZX icon">
</p>

<h1 align="center">Furry5ZX</h1>
<p align="center">A ZX Spectrum for jailbroken PS5 · <b>Beta v0.9.0</b> (Build 11) · <code>PPSA58201</code></p>

![Furry5ZX](docs/banner.png)

I grew up with the old Speccy and I wanted one on my PS5. A proper one, where you can plug a keyboard in and type
`10 PRINT` like it's 1983, with a front end that looks like something you'd actually want to switch on.

![Your games as a shelf of cassettes](docs/screenshots/shelf.png)

It's written in C with Vulkan. The Spectrum inside is r-lyeh's [Spectral](https://github.com/r-lyeh/Spectral).

## It's a beta

It runs well on my console (firmware 13.60) with a wired keyboard. I haven't tried it on other firmware, so let me know
how you get on. What's new in each version is in the [change log](CHANGELOG.md).

If you're enjoying it, you can [buy me a coffee](https://www.buymeacoffee.com/superfurry).

## What you get

- **A USB keyboard that works**, set up for the UK layout. Other layouts will have some punctuation in odd places
- **48K, 128K, +2, +2A and +3**, picked for you or set by hand
- **My Games** as a shelf of cassettes, wearing each game's own cover when there is one, or a plain list if you prefer.
  Show everything, just your favourites, or what you played recently
- **Rewind**: hold a button to wind back up to half a minute and have another go
- **Games from a USB stick**
- **A library of Spectrum titles** you can search by name and genre, with loading screens. Pick one and it downloads and
  runs
- **Your own files**: TAP, TZX, PZX, CSW, Z80, SNA, SZX, DSK, SCR and ROM, zipped or not
- **Instructions, maps, pictures and cheats** for games that have them
- **Five save states** per game, with little pictures, and screenshots
- **Instant loading**, or the real thing with the stripes and the screeching
- **Four picture styles**: sharp pixels, scanlines, smooth and a curved telly
- **Controller support** with buttons you can change for each game, and an on-screen keyboard if you've no real one
- **A welcome program** that doubles as a keyboard check
- **A tidy menu**, with the settings sorted into saves, machine, controls and picture

![The library](docs/screenshots/library.png)

| | |
| --- | --- |
| ![The menu](docs/screenshots/menu.png) | ![Save states](docs/screenshots/save-states.png) |
| ![Welcome program](docs/screenshots/welcome.png) | ![Curved television](docs/screenshots/television.png) |
| ![On-screen keyboard](docs/screenshots/screen-keyboard.png) | ![Controller buttons](docs/screenshots/buttons.png) |
| ![Key guide](docs/screenshots/guide.png) | |

## Install

1. Download `Furry5ZX-v0.9.0-beta.zip` from **Releases** and unzip it.
2. Copy the `PPSA58201` folder to `/data/homebrew/` on your PS5.
3. Plug in a keyboard if you've got one, and launch it.

## Your own games

Put them in `/data/Furry5ZX/roms/` (the folder is made the first time you run it). They appear under **My Games**.

Downloads, saved states, screenshots and settings live in `/data/Furry5ZX/` too. No games come with it.

**On a USB stick:** make a folder called `Furry5ZX` on the stick and put your games straight into it. They join your
shelf while the stick is in.

## Controls

While a game is running:

| Keyboard | Does |
| --- | --- |
| Shift / Ctrl | CAPS SHIFT / SYMBOL SHIFT |
| Arrows | Cursor keys in BASIC, joystick in games |
| Tab or Alt | Joystick fire |
| Esc or F1 | Menu |
| F2 / F3 | Save / load state |
| F4 | Tape play or stop |
| F5 | Reset |
| F6 | Change what the arrows do |
| F7 (hold) | Rewind |
| F8 | Back to the games |
| F9 / F11 | Screenshot / on-screen keyboard |
| F10 (hold) | Fast forward |

| Controller | Does |
| --- | --- |
| D-pad or left stick | Joystick |
| ✕ | Fire |
| □ / △ / ○ | SPACE / ENTER / 0 |
| L1 / R1 | 1 / 2 |
| R2 (hold) | Fast forward |
| L2 (hold) | Rewind |
| Touchpad | On-screen keyboard |
| Options | Menu |

On My Games, L3 or F2 switches between all games, favourites and recently played, and R3 or F3 swaps between the
cassettes and a list. The menus show their own keys along the bottom of the screen.

## About the downloads

The list of titles comes from [ZXDB](https://github.com/zxdb/ZXDB) and is built in. Games, covers, maps and the rest are
fetched from [Spectrum Computing](https://spectrumcomputing.co.uk) only when you look at or ask for them, so your
console needs to be online for that. Titles that are still on sale, or whose owners have said no, aren't downloaded.
Please keep it that way, and buy the ones you can.

## Buy me a coffee

If you're enjoying it, or you want to keep the tapes turning, you can
[buy me a coffee](https://www.buymeacoffee.com/superfurry). Scan the code or click it.

<a href="https://www.buymeacoffee.com/superfurry"><img src="docs/buy-me-a-coffee.png" width="220" alt="Buy me a coffee QR code"></a>

## Building

You'll need WSL (Ubuntu), the PS5 payload SDK and the PS5 Vulkan toolchain. See `tools/build-title.sh` for where it
expects them.

```
wsl -d Ubuntu -- bash tools/build-title.sh
```

`tools/host-app.sh` runs the checks and the whole app on a PC. After changing the version, the artwork or the tune, run
`tools/make_art.py`, `tools/make_theme.py` and `tools/make_presentation.py` with Windows Python.

## Credits

- Made by **RedHotBallBag** (Superfurry)
- The Spectrum is **Spectral** by r-lyeh, with chips by Andre Weissflog, ayumi by Peter Sovietov and the disk
  controller from Caprice32
- **ZXDB** and **Spectrum Computing** for decades of keeping track of it all
- **PS5SX2** by swordpdf, **prospero-win** and **ps5-native-gamepad-input-research** for showing how the keyboard and
  networking work
- Built on **PS5 Vulkan** by Mihawk-99, the **PS5 payload SDK**, **ps5-native-app-boilerplate** by BlackBearReloaded,
  **Mbed TLS** and **Mesa**. Thank you all
- Spectrum ROMs are copyright Amstrad, who kindly allow them to be passed on with emulators
- Fonts: Fraunces, DM Sans and JetBrains Mono (SIL Open Font Licence)

It isn't affiliated with or endorsed by Sinclair, Amstrad, Sky or Sony.

## Licence

The code is free software under the [GPL-3.0-or-later](LICENSE), so you can use it, change it and share it on the same
terms. The art, music and name are mine: pass them on with the app, but please don't use them for something else. Full
details are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
