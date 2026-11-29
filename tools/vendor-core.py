#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
Copies the parts of Spectral that Furry5ZX uses from upstream/ into core/spectral/, applying our
changes. Files we may not distribute (the WD1793 controller, the RZX library) or whose licence is not established
(TR-DOS, Pentagon, Multiface, DISCiPLE and third-party ROMs) are not copied: blanks stand in.

    python tools/vendor-core.py

Every change is listed here, so core/spectral/ can always be remade from a clean clone.
"""
import os
import re
import shutil
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "upstream", "src")
DST = os.path.join(ROOT, "core", "spectral")

FILES = """
emu.h emu_spk.h emu_ay.h emu_ayumi.h emu_fdc.h emu_z80.h emu_z80dasm.h
zx.h zx_ay.h zx_dis.h zx_txt.h zx_rom.h zx_embed.h zx_dsk.h zx_tap.h zx_tzx.h zx_sna.h zx_sav.h
zx_pal.h zx_ula.h zx_disciple.h
sys_string.h sys_video.h 3rd_stb_sprintf.h 3rd_deflate.h 3rd_zlib.h 3rd_gz.h 3rd_zip.h
res/roms/48 res/roms/128 res/roms/plus2 res/roms/plus341
res/snaps/ld16bas res/snaps/ld16bin res/snaps/ld48bas res/snaps/ld48bin res/snaps/ld128bas
res/snaps/ld128bin res/snaps/ldplus2bas res/snaps/ldplus2bin res/snaps/ldplus2abas
res/snaps/ldplus2abin res/snaps/ldplus3 res/snaps/ldplus3bas res/snaps/ldplus3bin
""".split()

# ROMs that are left out: array name -> size
BLANK_ROMS = {"rompentagon128": 0x8000, "romtrdos503": 0x4000, "rommf1": 0x2000, "rommf128": 0x2000,
              "rommf3": 0x2000, "romplus2c": 0x4000, "romlg18v07": 0x4000, "romsebasic": 0x4000}


def edit(name, old, new, count=1):
    path = os.path.join(DST, name)
    with open(path, "r", encoding="utf-8", errors="surrogateescape", newline="") as f:
        text = f.read()
    found = text.count(old)
    if found != count:
        raise SystemExit(f"{name}: expected {count} of {old!r}, found {found}")
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(text.replace(old, new))


def main():
    if os.path.isdir(DST):
        shutil.rmtree(DST)
    for name in FILES:
        out = os.path.join(DST, name)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        shutil.copyfile(os.path.join(SRC, name), out)
    shutil.copyfile(os.path.join(ROOT, "upstream", "LICENSE"), os.path.join(DST, "LICENSE"))

    # left-out ROMs
    with open(os.path.join(DST, "zx_embed.h"), "r", encoding="utf-8", newline="") as f:
        embed = f.read()
    for stem in ("pentagon128", "trdos503", "mf1", "mf128", "mf3", "plus2c", "lg18v07", "sebasic"):
        embed, n = re.subn(rf'^#include "res/roms/{stem}".*$', "", embed, flags=re.M)
        if n != 1:
            raise SystemExit(f"zx_embed.h: {stem} include not found")
    embed, n = re.subn(r'^#include "res/snaps/ldtrdos".*$', "", embed, flags=re.M)
    if n != 1:
        raise SystemExit("zx_embed.h: ldtrdos include not found")
    blanks = "".join(f"static unsigned char {k}[{v}]; /* not shipped */\n" for k, v in BLANK_ROMS.items())
    blanks += "static const unsigned char ldtrdos[1]; /* TR-DOS is not supported */\nstatic const unsigned ldtrdos_length = 0;\n"
    with open(os.path.join(DST, "zx_embed.h"), "w", encoding="utf-8", newline="") as f:
        f.write(blanks + embed)
    edit("zx_disciple.h", '#include "res/roms/disciple"', "static const unsigned char romdisciple[0x2000]; /* not shipped */ //")

    # the WD1793 (TR-DOS) controller may not be distributed
    edit("emu.h", '#include "emu_wd1793.h"', '#include "../glue/no_wd1793.h"')
    # nor is it clear that changed copies of the RZX (input recording) library may be
    edit("emu.h", '#include "emu_rzx.h"', "")
    edit("zx.h", '#include "zx_rzx.h"', '#include "../glue/no_rzx.h"')
    # the database, lens screen and palette picker belong to the desktop interface
    edit("zx.h", '#include "zx_db.h"', '#include "../glue/no_zxdb.h"')
    edit("zx.h", '#include "zx_lenslok.h"', "")
    with open(os.path.join(DST, "zx_pal.h"), "r", encoding="utf-8", errors="surrogateescape", newline="") as f:
        pal = f.read()
    # keep the palettes and palette_use, drop the on-screen picker
    start = pal.index("int pick_palette_colors(Tigr *app")
    end = pal.index("#endif // PALETTES_ONLY")
    with open(os.path.join(DST, "zx_pal.h"), "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(pal[:start] + pal[end:])

    # temporary files go in a folder the title can write (there is no usable working directory)
    for name in ("zx.h", "zx_pal.h", "zx_ula.h"):
        path = os.path.join(DST, name)
        with open(path, "r", encoding="utf-8", errors="surrogateescape", newline="") as f:
            text = f.read()
        with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write(re.sub(r'"\.Spectral/([^"]*)"', r'core_tmp_join("/\1")', text))

    rev = subprocess.run(["git", "-C", os.path.join(ROOT, "upstream"), "rev-parse", "--short", "HEAD"],
                         capture_output=True, text=True).stdout.strip()
    with open(os.path.join(DST, "README.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write(f"""# Spectral emulator core (vendored)

From https://github.com/r-lyeh/Spectral at commit {rev}, under its own licence (`LICENSE`:
public domain / 0BSD / MIT-0). `emu_fdc.h` is GPL-2.0-or-later (Caprice32). The ROMs in `res/roms`
are Copyright Amstrad, who permit their distribution with an emulator.

Do not edit these files by hand: change `tools/vendor-core.py` and run it again.
""")
    print(f"vendored {len(FILES)} files from {rev}")


if __name__ == "__main__":
    main()
