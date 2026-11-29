<p align="center">
  <img src="sce_sys/icon0.png" width="180" alt="Furry5ZX icon">
</p>

<h1 align="center">Furry5ZX</h1>
<p align="center">A ZX Spectrum for jailbroken PS5 · <b>Beta v0.9.0</b> (Build 13) · <code>PPSA58201</code></p>

![Furry5ZX](docs/banner.png)

## What is it?

It's a ZX Spectrum on your PS5. Plug a keyboard in and you can type `10 PRINT` like it's 1983, or sit back with the pad
and play. Your games stand on a shelf of cassettes, there's a library of thousands more to search, and if you miss the
screeching and the stripes while a tape loads, you can have those back too.

## Why does it exist?

I grew up with the old Speccy and I wanted one on my PS5. A proper one. Not just a black screen and a file list, but
something you'd actually want to switch on: real keyboard, tapes on a shelf with their own covers, and a telly with a
bit of a bend in it.

So I made it. It's written in C with Vulkan, and the Spectrum inside is r-lyeh's
[Spectral](https://github.com/r-lyeh/Spectral), which does the clever part.

![Your games as a shelf of cassettes](docs/screenshots/shelf.png)

## On the curved telly

Bent glass and scanlines, as nature intended.

| Old Tower | Genesis: Dawn of a New Day |
| --- | --- |
| ![Old Tower on the curved television](docs/screenshots/tv-old-tower.png) | ![Genesis on the curved television](docs/screenshots/tv-genesis.png) |
| **Alter Ego** | **Gem Chaser** |
| ![Alter Ego on the curved television](docs/screenshots/tv-alter-ego.png) | ![Gem Chaser on the curved television](docs/screenshots/tv-gem-chaser.png) |

## Or pin sharp

If you'd rather count the pixels.

| | |
| --- | --- |
| ![Old Tower with sharp pixels](docs/screenshots/old-tower.png) | ![Genesis with sharp pixels](docs/screenshots/genesis.png) |
| ![Alter Ego with sharp pixels](docs/screenshots/alter-ego.png) | ![Gem Chaser with sharp pixels](docs/screenshots/gem-chaser.png) |

The games shown are freeware, still copyright of the people who made them, and don't come with the app: **Old Tower**
and **Alter Ego** by RetroSouls, **Genesis: Dawn of a New Day** by RetroWorks, and **Gem Chaser** by Bob's Stuff, from
Electric Wolf's original. Go and enjoy their work.

## It's a beta

It runs well on my console (firmware 13.60) with a wired keyboard. I haven't tried it on other firmware, so let me know
how you get on. What's in each version is in the [change log](CHANGELOG.md).

## Everything it does

### The machine

- **48K, 128K, +2, +2A and +3.** It picks the right one for each game, or you can pin it to 48K, 128K, +2 or +3
- **USB keyboards work**, set up for the UK layout. Other layouts will have some punctuation in odd places
- **No keyboard?** There's an on-screen one, with all the keys
- **Controller support**, with Kempston, Sinclair, Cursor or QAOPM joystick, and buttons you can change for each game
- **Instant loading**, or real speed with the noise and the stripes
- **Fast forward**, for the slow bits
- **Rewind.** Hold a button to wind back up to half a minute. You never fell off that ledge

### Your games

- **My Games** is a shelf of cassettes, each wearing the game's own cover where there is one. Or a plain list, if you're
  sensible like that
- **Show** all your games, your favourites, or what you played recently
- **Import from USB** with one button. It finds every Spectrum file on the stick, in any folder, and copies it over
- **Or play straight off the stick** without copying anything
- **Delete** downloads you've gone off
- **Your own files:** TAP, TZX, PZX, CSW, Z80, SNA, SZX, DSK, SCR and ROM, zipped or not

### The library

- **Thousands of Spectrum titles** to search by name or genre, sorted by name, rating or newest, with loading screens
- **Pick one and it downloads and runs.** Next time it's on your shelf, no internet needed
- **Instructions, maps, pictures and cheats** for the games that have them. Maps zoom, cheats switch on and off

### Saving and showing off

- **Five save states** for every game, each with a little picture
- **Screenshots**
- **Four picture styles:** sharp pixels, TV scanlines, smooth and the curved television
- **A welcome program** that checks your keyboard. It can be told to stop

### A menu that makes sense

Settings are sorted into **saves and extras**, **machine and tape**, **controls**, and **picture and start-up**, so you
can find the thing you're after.

| | |
| --- | --- |
| ![The library](docs/screenshots/library.png) | ![The menu](docs/screenshots/menu.png) |
| ![Save states](docs/screenshots/save-states.png) | ![On-screen keyboard](docs/screenshots/screen-keyboard.png) |
| ![Controller buttons](docs/screenshots/buttons.png) | ![Key guide](docs/screenshots/guide.png) |
| ![Welcome program](docs/screenshots/welcome.png) | |

## Install

1. Download `Furry5ZX-v0.9.0-beta.zip` from **Releases** and unzip it.
2. Copy the `PPSA58201` folder to `/data/homebrew/` on your PS5.
3. Plug in a keyboard if you've got one, and launch it.

You'll need your console online to download games and covers. No games come with it.

## Getting your own games on

**From a USB stick:** plug it in, go to My Games and press **L1** or **F10** (or choose **Import games from USB** in the
menu). Every Spectrum file on the stick is copied to your console. Ones you already have are skipped, and you can pull
the stick out afterwards.

**Leaving them on the stick:** put them straight into a folder called `Furry5ZX` and they join your shelf while it's in.

**By hand:** copy them to `/data/Furry5ZX/roms/` (the folder is made the first time you run it).

Downloads, saved states, screenshots and settings live in `/data/Furry5ZX/` too.

## Controls

### While you're playing

| Keyboard | Does |
| --- | --- |
| Shift / Ctrl | CAPS SHIFT / SYMBOL SHIFT |
| Shift + Space | BREAK |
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
| L2 (hold) | Rewind |
| R2 (hold) | Fast forward |
| Touchpad | On-screen keyboard |
| Options | Menu |

### On My Games

| Controller | Keyboard | Does |
| --- | --- | --- |
| ✕ | Enter | Play |
| □ | F4 | Favourite |
| △ | Delete | Delete a download (it asks first, and keeps your save states) |
| L1 | F10 | Import from USB |
| L3 | F2 | All games, favourites or recently played |
| R3 | F3 | Cassettes or list |
| L2 / R2 | Page Up / Page Down | Jump along |
| Touchpad | F5 | Instructions, maps and cheats |
| R1 | Tab | The library |
| Options | F1 | Menu |

Typing a letter jumps to that title. The menus show their own keys along the bottom of the screen.

## About the downloads

The list of titles comes from [ZXDB](https://github.com/zxdb/ZXDB) and is built in. Games, covers, maps and the rest are
fetched from [Spectrum Computing](https://spectrumcomputing.co.uk) only when you look at or ask for them. Titles that are
still on sale, or whose owners have said no, aren't downloaded. Please keep it that way, and buy the ones you can.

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

## Thank you

- Made by **RedHotBallBag** (Superfurry)
- The Spectrum is **Spectral** by r-lyeh, with chips by Andre Weissflog, ayumi by Peter Sovietov and the disk
  controller from Caprice32
- **ZXDB** and **Spectrum Computing** for decades of keeping track of it all
- **PS5SX2** by swordpdf, **prospero-win** and **ps5-native-gamepad-input-research** for showing how the keyboard and
  networking work
- Built on **PS5 Vulkan** by Mihawk-99, the **PS5 payload SDK**, **ps5-native-app-boilerplate** by BlackBearReloaded,
  **Mbed TLS** and **Mesa**
- The little miner on the tapes is from my own game, Lantern Miner
- Spectrum ROMs are copyright Amstrad, who kindly allow them to be passed on with emulators
- Fonts: Fraunces, DM Sans and JetBrains Mono (SIL Open Font Licence)

It isn't affiliated with or endorsed by Sinclair, Amstrad, Sky or Sony.

## Licence

The code is free software under the [GPL-3.0-or-later](LICENSE), so you can use it, change it and share it on the same
terms. The art, music and name are mine: pass them on with the app, but please don't use them for something else. Full
details are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
