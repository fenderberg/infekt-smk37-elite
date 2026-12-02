#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(cd "$here/../../../fm1" && pwd)
base=${FM1_BASE:-"$app/../../fm1-base"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 "$here/../../elite_factory.py" "$app/../../../downloads/infekt-fm1_installer_1.19.8.zip" "$tmp/elite_factory.inc"
# Run the actual serializer and decoder beside the production flash backends.
sed -n '/^#define FV_OFF /,/^#define FV_V1 /p; /^static UI_LATE int fv_put(void).*the favorites into/,/^}/p; /^static UI_LATE void fv_load(void).*app_init/,/^}/p' "$app/app.c" > "$tmp/favorites.inc"
sed -n '/^static uint8_t ub_full\[/,/^#ifdef HYB_SHIMMER/{ /^#ifdef HYB_SHIMMER/!p; }' "$app/app.c" > "$tmp/scan.inc"
sed -n '/^static void elite_patch_pads(/,/^}/p' "$app/elite_panel.c" > "$tmp/pad_gesture.inc"
sed -n '/^#define ELITE_OLD_INIT /p; /^static uint32_t elite_old_patch(/,/^}/p; /^static uint32_t ub_wire_bank(uint32_t bank)$/,/^}/p; /^static char ub_bank_letter(/p' "$app/app.c" |
    sed '/return bank; }/d; /UB_L0 + bank/d' > "$tmp/patch_ids.inc"
cc -std=c11 -Wall -Werror -Wno-unused-function -I"$app" -I"$base/device" -I"$tmp" \
    "$here/elite_storage_test.c" -o "$tmp/check"
"$tmp/check"
