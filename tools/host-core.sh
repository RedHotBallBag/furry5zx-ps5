#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the Spectrum core for the desktop and runs its headless checks.
#   wsl -d Ubuntu -- bash tools/host-core.sh
set -euo pipefail
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
W="${HOST_WORK:-$HOME/furry5zx-host}/core"
mkdir -p "$W/tmp" "$PROJ/tests/shots"
# the core's own sources are not ours to tidy, so their warnings are off
clang -g -std=gnu17 -O2 -fms-extensions -Wno-microsoft-anon-tag -w -c "$PROJ/core/glue/spectral_core.c" -o "$W/core.o"
clang -g -std=gnu17 -O1 -Wall -Wextra "$PROJ/tests/core_runner.c" "$W/core.o" -lm -o "$W/core_runner"
"$W/core_runner" "$W/tmp" "$PROJ/assets/demo/welcome.tap" "$PROJ/tests/shots"
clang -g -std=gnu17 -O1 -Wall -Wextra "$PROJ/tests/emu_realtime.c" "$PROJ/core/emu.c" "$W/core.o" -lm -lpthread -o "$W/emu_realtime"
"$W/emu_realtime" "$W/tmp" "$PROJ/assets/demo/welcome.tap"
# zipped, gzipped and snapshot files (the snapshot is Spectral's own test program, used here only)
python3 -I -c 'import sys, zipfile, gzip
z = zipfile.ZipFile(sys.argv[2] + "/zipped.zip", "w", zipfile.ZIP_DEFLATED); z.write(sys.argv[1], "welcome.tap"); z.close()
open(sys.argv[2] + "/gzipped.tap.gz", "wb").write(gzip.compress(open(sys.argv[1], "rb").read()))
# an empty +3 format disk: 40 tracks of nine 512-byte sectors
d = bytearray(b"MV - CPCEMU Disk-File\r\nDisk-Info\r\n".ljust(34, b"\0") + b"Furry5ZX".ljust(14, b"\0"))
d += bytes([40, 1]) + (0x1300).to_bytes(2, "little"); d = d.ljust(256, b"\0")
for t in range(40):
    h = bytearray(b"Track-Info\r\n".ljust(16, b"\0") + bytes([t, 0, 0, 0, 2, 9, 0x4e, 0xe5]))
    for sec in range(1, 10):
        h += bytes([t, 0, sec, 2, 0, 0, 0, 2])
    d += h.ljust(256, b"\0") + b"\xe5" * 4608
open(sys.argv[2] + "/blank.dsk", "wb").write(d)' "$PROJ/assets/demo/welcome.tap" "$W"
clang -g -std=gnu17 -O1 -Wall -Wextra "$PROJ/tests/load_check.c" "$W/core.o" -lm -o "$W/load_check"
extra=()
[ -d "$PROJ/upstream/src/tests" ] && extra+=("$PROJ/upstream/src/tests/KeyJoyTest-v.003.025.z80" "$PROJ/upstream/src/tests/snowhold.tap")
"$W/load_check" "$W/tmp" "$W/zipped.zip" "$W/gzipped.tap.gz" "$W/blank.dsk" "${extra[@]}"
