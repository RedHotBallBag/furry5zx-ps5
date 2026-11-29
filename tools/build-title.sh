#!/usr/bin/env bash
# PS5 title build. Run inside WSL from the project folder:
#   wsl -d Ubuntu -- bash tools/build-title.sh                          # LTO     -> build/<ID>
#   wsl -d Ubuntu -- env LTO=0 OUT_SUFFIX=-safe bash tools/build-title.sh   # no LTO  -> build/<ID>-safe
#
# Copyright (C) 2026 RedHotBallBag
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Uses the link recipe from PS5 Vulkan (tools/radv-link.sh, Copyright (C) 2026 Mihawk-99) in a private copy of
# that project ($SPIKE_ROOT). The payload SDK is only read.
set -euo pipefail

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=/dev/null
source "$PROJ/title.conf"
root="${SPIKE_ROOT:-$HOME/$APP_SLUG-spike}"
mesa="${PS5_MESA_FORK:-$HOME/rpcs3-PS5/deps/PS5_Mesa}"
archive="${RADV_ARCHIVE:-$root/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a}"
sdk_root="${PS5_SDK:-$HOME/rpcs3-PS5/deps/sdk-rpcs3}"
native="$root/tooling/native"
tool="$root/build/host/ps5-native-tool"
work="$root/build/$APP_SLUG"
title="$TITLE_ID"
param="$PROJ/sce_sys/param.json" # raise contentVersion with every release

for f in "$archive" "$tool" "$sdk_root/bin/prospero-lld" "$mesa/include/vulkan/vulkan.h" "$PROJ/sce_sys/icon0.png"; do
    [[ -e $f ]] || { echo "missing $f" >&2; exit 2; }
done

export PS5_CLANG="${PS5_CLANG:-$(command -v clang)}"
grep -q "\"titleId\": \"$title\"" "$param" || { echo "param.json titleId is not $title" >&2; exit 2; }

# the work folder is shared: refuse to run beside another build
mkdir -p "$root/build"
exec 9> "$root/build/.title-build.lock"
flock -n 9 || { echo "another build is using $root" >&2; exit 2; }

rm -rf "$work"; mkdir -p "$work/obj" "$work/stubs" "$work/gen"
cc() { PS5_PAYLOAD_SDK="$sdk_root" sh "$root/tooling/prospero-clang18" "$@"; }

bash "$PROJ/tools/gen-shaders.sh" "$work/gen"

LTO_FLAG=()
[ "${LTO:-1}" = 1 ] && LTO_FLAG=(-flto)
echo "compiling: -O2 ${LTO_FLAG[*]:-(no LTO)}"
# -fno-math-errno: sqrt becomes an instruction (no libm import)
MYFLAGS=("-DAPP_NAME=\"$APP_NAME\"" "-DAPP_SLUG=\"$APP_SLUG\"" -std=gnu17 -O2 -fno-math-errno -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable "${LTO_FLAG[@]}"
         -ffunction-sections -fdata-sections
         -ffile-prefix-map="$PROJ"=. -fdebug-prefix-map="$PROJ"=. -fmacro-prefix-map="$PROJ"=. # no local paths in the shipped binary
         -I "$mesa/include" -I "$work/gen" -I "$PROJ/ps5/gfx" -I "$PROJ/ps5/app" -I "$PROJ/ps5/kbd")
objs=()
for src in "$PROJ/ps5/gfx/vkr.c" "$PROJ"/ps5/app/*.c "$PROJ"/ps5/kbd/*.c "$PROJ/core/emu.c" "$PROJ/ps5/db/db.c" "$PROJ/ps5/net/fetch.c" "$PROJ/ps5/net/net_console.c" "$PROJ/ps5/platform/main_ps5.c"; do
    o="$work/obj/$(basename "$src" .c).o"; objs+=("$o")
    cc "${MYFLAGS[@]}" -c "$src" -o "$o" &
    while [ "$(jobs -r | wc -l)" -ge "$(nproc)" ]; do wait -n; done
done
# TLS: the library as shipped, then the client and our face of it
tls="$PROJ/ps5/third_party/mbedtls"
MB=(-DMBEDTLS_CONFIG_FILE='"ps5sx2_mbedtls_config.h"' -I "$tls/port" -I "$tls/include" -I "$tls/library")
COMMON=(-O2 "${LTO_FLAG[@]}" -ffunction-sections -fdata-sections
        -ffile-prefix-map="$PROJ"=. -fdebug-prefix-map="$PROJ"=. -fmacro-prefix-map="$PROJ"=.)
while read -r f; do
    o="$work/obj/mbed_${f%.c}.o"; objs+=("$o")
    cc -std=gnu17 -w "${COMMON[@]}" "${MB[@]}" -c "$tls/library/$f" -o "$o" &
    while [ "$(jobs -r | wc -l)" -ge "$(nproc)" ]; do wait -n; done
done < <(tr -d '\r' < "$tls/files.txt")
o="$work/obj/mbed_platform.o"; objs+=("$o")
cc -std=gnu17 -w "${COMMON[@]}" "${MB[@]}" -c "$tls/port/ps5sx2_mbedtls_platform.c" -o "$o" &
for src in fe_https net; do
    o="$work/obj/${src}_cpp.o"; objs+=("$o")
    cc -std=c++20 -fno-exceptions -fno-rtti -w "${COMMON[@]}" "${MB[@]}" -I "$PROJ/ps5/net" -c "$PROJ/ps5/net/$src.cpp" -o "$o" &
done

# the emulator core: not our code to tidy, so its warnings are off
o="$work/obj/spectral_core.o"; objs+=("$o")
cc -std=gnu17 -O2 -fms-extensions -Wno-microsoft-anon-tag -w "${LTO_FLAG[@]}" -ffunction-sections -fdata-sections \
    -ffile-prefix-map="$PROJ"=. -fdebug-prefix-map="$PROJ"=. -fmacro-prefix-map="$PROJ"=. \
    -c "$PROJ/core/glue/spectral_core.c" -o "$o" &
cc -std=c++20 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c "$native/app_crt.cpp" -o "$work/obj/app_crt.o" &
cc -std=c++20 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c "$native/app_cpp_runtime.cpp" -o "$work/obj/app_cpp_runtime.o" &
wait
for o in "${objs[@]}"; do [[ -s $o ]] || { echo "did not compile: $o" >&2; exit 1; }; done
echo "compiled"

module_sdk=0x02000009
companion_sdk=0x08050001
fself_magic=0x1D3D154F
stub() {
    local library=$1 source=$2
    cc -std=c11 -O2 -fPIC -c "$root/$source" -o "$work/obj/${library}_stub.o"
    "$sdk_root/bin/prospero-lld" --shared -soname "${library}.prx" -o "$work/stubs/${library}.so" "$work/obj/${library}_stub.o"
}
stub libSceAgc vendor/ps5/sdk/stubs/agc_canary_link_stub.c
stub libSceAgcDriver vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c

# shellcheck source=/dev/null
source "$root/tools/radv-link.sh"
radv_link_recipe "$root" "$sdk_root" "$archive" || exit 2
# A title publishes no exports; weak references nothing defines resolve to 0 instead of becoming imports no module exports.
printf '{
    local: *;
};
' > "$work/title-local.map"
radv_link_flags+=(--version-script "$work/title-local.map")
"$sdk_root/bin/prospero-lld" --error-limit=0 -z nodynamic-undefined-weak "${radv_linker_script[@]}" --eh-frame-hdr "${radv_link_flags[@]}" \
    --version-script "$native/app-symbols.map" --exclude-libs=ALL -e _start -o "$work/llvm-pie.elf" \
    "$work/obj/app_crt.o" "$work/obj/app_cpp_runtime.o" "${objs[@]}" \
    "$work/stubs/libSceAgc.so" "$work/stubs/libSceAgcDriver.so" \
    "${radv_link_inputs[@]}" --as-needed "$sdk_root"/target/lib/*.so

# Refuse imports no loaded module exports (they would be null at run time), here and not on the console.
null_imports=$(comm -23 <("$sdk_root/bin/llvm-nm" -D --undefined-only "$work/llvm-pie.elf" |
        awk '$1 == "U" { sub(/@.*/, "", $2); print $2 }' | sort -u) \
    <(for library in "$sdk_root"/target/lib/*.so "$work/stubs/libSceAgc.so" "$work/stubs/libSceAgcDriver.so"; do
        case ${library##*/} in libkernel_sys.so | libScePosixForWebKit.so) continue ;; esac
        "$sdk_root/bin/llvm-nm" -D --defined-only "$library" 2>/dev/null | awk '{ print $NF }'
    done | sort -u))
if [[ -n $null_imports ]]; then
    echo "imports no module a title loads exports (null at run time): ${null_imports//$'\n'/ }" >&2
    exit 1
fi
echo "link ok, no null imports"
"$tool" link --in "$work/llvm-pie.elf" --out "$work/eboot.elf" \
    --stub-dir "$sdk_root/target/lib" --stub "$work/stubs/libSceAgc.so" \
    --stub "$work/stubs/libSceAgcDriver.so" --module-sdk "$module_sdk" \
    --companion-sdk "$companion_sdk" --file-name eboot.elf

app="$root/dist/$title"
rm -rf -- "$app"
mkdir -p "$app/sce_sys" "$app/sce_module"
"$tool" self --sign --in "$work/eboot.elf" --out "$app/eboot.bin" --magic "$fself_magic"
cp "$param" "$PROJ/sce_sys/icon0.png" "$app/sce_sys/"
cp -r "$PROJ/assets" "$app/assets"
# the games database ships unpacked
gzip -dc "$PROJ/assets/db/Spectral.db.gz" > "$app/assets/db/zxdb.txt"
rm "$app/assets/db/Spectral.db.gz"
rm -rf "$app/assets/art" "$app/assets/brand" # source art and home screen files
cp "$PROJ/ps5/third_party/mbedtls/LICENSE" "$app/LICENSE-MBEDTLS"
cp "$PROJ/LICENSE" "$PROJ/THIRD_PARTY_NOTICES.md" "$app/"
cp "$PROJ/core/spectral/LICENSE" "$app/LICENSE-SPECTRAL"
# optional home screen art and music
if [[ -f $PROJ/assets/brand/pic.dds ]]; then
    cp "$PROJ/assets/brand/pic.dds" "$app/sce_sys/pic0.dds"
    cp "$PROJ/assets/brand/pic.dds" "$app/sce_sys/pic1.dds"
fi
for f in pic1.png snd0.at9; do
    if [[ -f $PROJ/assets/brand/$f ]]; then cp "$PROJ/assets/brand/$f" "$app/sce_sys/"; fi
done
[[ -f $root/runtime/libc.prx ]] || bash "$root/tools/rebuild-libc.sh"
(cd "$root/runtime" && sha256sum --check --strict --quiet libc.prx.sha256)
cp "$root/runtime/libc.prx" "$app/sce_module/libc.prx"
"$tool" self --inspect --file "$app/sce_module/libc.prx" > /dev/null
"$tool" self --inspect --file "$app/eboot.bin" > /dev/null

out_name="$title${OUT_SUFFIX:-}"
rm -rf "$PROJ/build/$out_name"; mkdir -p "$PROJ/build"
cp -r "$app" "$PROJ/build/$out_name"
ls -l "$PROJ/build/$out_name" "$PROJ/build/$out_name/sce_sys"
echo "BUILD_OK  eboot $(stat -c %s "$app/eboot.bin") bytes -> build/$out_name"
