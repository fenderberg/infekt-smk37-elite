#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build locally with the InfeKt toolchain. Argument: a clone of fenderberg/fm1-base
# with its fenderberg/felucca-bsp submodule and the two commits below available.
set -euo pipefail
port=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$port/../../.." && pwd)
version=1.0.0
package="InfeKt-SMK37-Elite-$version-usb.fwsc"
board=$(cd "${1:?supply the SMK fm1-base checkout}" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export FM1_BASE="$work/platform"
export JIELI_TOOLCHAIN=${JIELI_TOOLCHAIN:-"$HOME/.jieli/toolchain"}
export AC79_SDK=${AC79_SDK:?supply the JieLi AC79 SDK checkout}
mkdir -p "$FM1_BASE" "$work/firmware" "$work/loader-base"
archive="$repo/downloads/infekt-fm1-1.19.8-fm1-base-src.tar.gz"
echo "f906b57f710bb2a7016ca30254dfc9528d53c219c08b84511813412da4d2b1ab  $archive" | sha256sum -c -
tar xf "$archive" --strip-components=1 -C "$FM1_BASE"
patch --batch --fuzz=0 -s -p1 -d "$FM1_BASE" < "$port/platform.patch"
git -C "$board" archive 5537318ab0cdac664bffead6a815b4045ae51583 | tar xf - -C "$work/loader-base"
git -C "$board/bsp" archive ce495f4da0f676482bb847739685a82bb5674af1 | tar xf - -C "$work/loader-base/bsp"
tar -C "$repo/firmware" --exclude=build --exclude=web -cf - cleaner | tar -C "$work/firmware" -xf -
app="$work/firmware/cleaner/fm1"
python3 "$app/make_engine.py"
python3 "$app/../tools/elite_factory.py" "$repo/downloads/infekt-fm1_installer_1.19.8.zip" "$app/elite_factory.inc"
python3 "$app/build_variant.py" --set ram_text_kb=92 -- "$app" --no-ble --board smk37 --model elite --release "$version" --app-only
out="$app/build/smk37-elite"
python3 "$app/stack_check.py" "$out/cleaner-usb-smk37-elite.dis"
python3 "$port/package.py" "$work" "$out" "$version"
dest="$repo/downloads"
cp "$out/$package" "$dest/"
sha256sum "$dest/$package"
