#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs every desktop check: the keyboard reader, the emulator core, then the whole app on software
# Vulkan with a scripted keyboard and pad. Screenshots go to tests/shots/.
#   wsl -d Ubuntu -- bash tools/host-app.sh [height]
set -euo pipefail
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$PROJ/title.conf"
W="${HOST_WORK:-$HOME/$APP_SLUG-host}"
H="${1:-1080}"
HDR="${PS5_MESA_FORK:-$HOME/rpcs3-PS5/deps/PS5_Mesa}/include"
mkdir -p "$W/gfx" "$PROJ/tests/shots"
rm -rf "$W/data" && mkdir -p "$W/data"
rm -f "$PROJ/tests/shots/"*
bash "$PROJ/tools/gen-shaders.sh" "$W/gfx"

# the keyboard reader against a pretend console, then the emulator core on its own
clang -g -std=gnu17 -O1 -Wall -Wextra -Wno-unused-parameter -I"$PROJ/ps5/kbd" "$PROJ/ps5/host/kbd_test.c" -lpthread -o "$W/kbd_test"
"$W/kbd_test"
bash "$PROJ/tools/host-core.sh"
# the database on the real data, and the TLS client against local servers
gzip -dc "$PROJ/assets/db/Spectral.db.gz" > "$W/zxdb.txt"
clang -g -O1 -Wall -Wextra "$PROJ/tests/db_check.c" "$PROJ/ps5/db/db.c" -o "$W/db_check"
"$W/db_check" "$W/zxdb.txt" | grep "^\[test\]"
bash "$PROJ/tools/host-net.sh"
# the assets as the console build lays them out, and a zipped program to "download"
rm -rf "$W/assets" && mkdir -p "$W/assets/db"
cp -r "$PROJ/assets/fonts" "$PROJ/assets/demo" "$PROJ/assets/covers" "$W/assets/"
cp "$W/zxdb.txt" "$W/assets/db/zxdb.txt"
python3 -I -c 'import sys, zipfile
z = zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED); z.write(sys.argv[1], "welcome.tap"); z.close()' \
    "$PROJ/assets/demo/welcome.tap" "$W/game.zip"

clang -g -std=gnu17 -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable \
    -DAPP_NAME="\"$APP_NAME\"" -DAPP_SLUG="\"$APP_SLUG\"" -DF5_USB_ROOT="\"$W/data/usb\"" \
    -I"$HDR" -I"$W/gfx" -I"$PROJ/ps5/gfx" -I"$PROJ/ps5/host" -I"$PROJ/ps5/app" -I"$PROJ/ps5/kbd" \
    "$PROJ/ps5/db/db.c" "$PROJ/ps5/net/fetch.c" "$PROJ/ps5/host/net_fake.c" \
    "$PROJ"/ps5/gfx/vkr.c "$PROJ"/ps5/app/*.c "$PROJ/core/emu.c" "$W/core/core.o" "$PROJ/ps5/host/vk_host.c" "$PROJ/ps5/host/app_shots.c" \
    -l:libvulkan.so.1 -lz -lm -lpthread -o "$W/app_shots"
"$W/app_shots" "$W/data" "$W/assets" "$PROJ/tests/shots" "$W/game.zip" "$H"
ls "$PROJ/tests/shots"
