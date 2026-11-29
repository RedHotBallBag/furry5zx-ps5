# Licences and credits

This file ships inside the title folder.

## This project

Furry5ZX Copyright (C) 2026 RedHotBallBag, GNU GPL version 3 or later (see `LICENSE`). No warranty.

## Artwork and music

The icon, the home screen pictures, the home screen tune, the cassette covers (`assets/covers/`) and the
Lantern Miner miner (`assets/art/miner.png`) are Copyright (C) 2026 RedHotBallBag and are not covered by
the GPL. You're welcome to pass them on unchanged as part of Furry5ZX. The welcome program
(`assets/demo/welcome.tap`, written out by `tools/make_demo_tap.py`) is GPL like the rest of the code.

## The Spectrum

| What | From | Licence |
| --- | --- | --- |
| Emulator core (`core/spectral/`) | Spectral, r-lyeh (github.com/r-lyeh/Spectral) | Public domain / 0BSD / MIT-0 |
| Z80, beeper and AY chips inside it | chips, Andre Weissflog (floooh) | zlib |
| Second AY chip (`emu_ayumi.h`) | ayumi, Peter Sovietov | MIT |
| +3 disk controller (`emu_fdc.h`) | Caprice32, Copyright (C) 1997-2004 Ulrich Doewich | GPL-2.0-or-later |
| Unzipping (`3rd_deflate.h`, `3rd_zlib.h`) | miniz, Rich Geldreich and others | MIT or public domain |
| `3rd_zip.h`, `3rd_gz.h` | r-lyeh | Public domain |
| `3rd_stb_sprintf.h` | Sean Barrett | MIT or public domain |
| Spectrum ROMs (`core/spectral/res/roms/`) | Copyright (C) 1982-1987 Amstrad | see below |

Amstrad plc have kindly given permission for the redistribution of their copyrighted material (the
Spectrum ROMs) with emulators, but retain that copyright.

Left out of the original on purpose: the TR-DOS disk controller and the RZX recording library (their
terms don't clearly allow them to be passed on here), and the Pentagon, TR-DOS, Multiface, DISCiPLE and
other third-party ROMs.

## Library and downloads

| What | From | Licence |
| --- | --- | --- |
| Games database (`assets/db/`) | ZXDB (github.com/zxdb/ZXDB), as trimmed by Spectral | Open Database License 1.0 (opendatacommons.org/licenses/odbl/1-0/); titles' details only, no games |
| TLS library (`ps5/third_party/mbedtls/`) | Mbed TLS | Apache-2.0 or GPL-2.0-or-later |
| HTTPS client (`ps5/net/fe_https*`) | PS5SX2, Copyright (C) 2026 swordpdf; includes Mozilla's root certificates (MPL-2.0) | GPL-3.0-or-later |
| Console DNS and sockets (`ps5/net/net_console.c`) | emberSX, after LaunchBum | GPL-3.0-or-later |
| File choice and mirrors | Spectral, r-lyeh | Public domain |

Games, covers, maps and instructions are not part of Furry5ZX. They are fetched from Spectrum Computing
(spectrumcomputing.co.uk) only for the games you look at or ask for, and titles marked as denied or still
on sale are not downloaded. They belong to whoever made them.

## Code adapted into the app

| What | From | Licence |
| --- | --- | --- |
| Display and Vulkan set-up (`ps5/platform/main_ps5.c`, `ps5/gfx/vkr.c`) | PS5 Vulkan, Copyright (C) 2026 Mihawk-99 | GPL-3.0-or-later |
| Audio output approach | PS5SX2 (github.com/Swordpdf/PS5SX2) | GPL-3.0 |
| Keyboard record layout and module loading (`ps5/kbd/`) | PS5SX2 (github.com/Swordpdf/PS5SX2), prospero-win (mpereiraesaa), ps5-native-gamepad-input-research (BlackBearReloaded) | GPL-3.0, LGPL-2.1-or-later |
| Controller handling approach | ROM Vault, from ps5-native-app-boilerplate by BlackBearReloaded | GPL-3.0-or-later |
| `stb_image.h`, `stb_truetype.h` | Sean Barrett (github.com/nothings/stb) | MIT or public domain |

## Built into a released title

| What | From | Licence |
| --- | --- | --- |
| Start-up code, C++ allocation runtime, `sce_module/libc.prx` | ps5-native-app-boilerplate, BlackBearReloaded and Mihawk-99 | GPL-3.0-or-later |
| Link recipe and graphics import stubs | PS5 Vulkan, Mihawk-99 | GPL-3.0-or-later |
| Payload SDK and platform layer | ps5-payload-dev/sdk and Mihawk-99's fork | GPL-3.0-or-later |
| RADV Vulkan driver | Mesa, PS5 fork by Mihawk-99 | MIT and others listed in Mesa |
| libc++, libc++abi, libunwind, compiler built-ins | LLVM | Apache-2.0 with LLVM exception |

Fonts: Fraunces, DM Sans and JetBrains Mono, SIL Open Font Licence 1.1 (see `assets/fonts/LICENSES.txt`).

## Source code

The complete source for a released build is this repository at the matching release tag, plus these exact
versions of the projects it builds with:

| Project | Revision |
| --- | --- |
| [PS5_Vulkan](https://github.com/lavavex/PS5_Vulkan) | `5b5e4fc2d80fdb67a4f61ba9e6a8a424026bb8a5` |
| [PS5_Mesa](https://github.com/lavavex/PS5_Mesa) (the RADV driver) | `7b59ef27c1b09b9671bc4153c41940c3155c3af2` |
| [PS5_PayloadSDK](https://github.com/lavavex/PS5_PayloadSDK) | `b5efad528e0ac1b8289f39d72a0e890ff68ff0a6` (driver built against `b83202be73e930050e00de0f1b4d9ec46c0391bf`) |
| [PS5_LLVM](https://github.com/lavavex/PS5_LLVM) | `be5b58f51c93c67947b7e18cd45c2f9913f2c311` |

`tools/build-title.sh` is the script that builds the release. If any of those links stop working, open an
issue and I'll sort you out a copy.

## Not affiliated

Furry5ZX is a fan-made Spectrum emulator. It isn't affiliated with or endorsed by Sinclair, Amstrad, Sky,
Spectrum Computing, the makers of ZXDB or Spectral, or Sony. "ZX Spectrum" belongs to its owner.
