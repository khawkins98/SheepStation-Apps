#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
sdk=${CLASSIC_SDK:?Set CLASSIC_SDK to a local git checkout of mathieutozer/classic-sdk}
pin=$(cat tools/classic-sdk.lock)
work="$PWD/build/pressview"
mkdir -p "$work/PressView/Generated"
temp=$(mktemp -d "$work"/sdk-XXXXXX)
trap 'rm -rf "$temp"' EXIT
git -C "$sdk" archive --format=tar -o "$temp/sdk.tar" "$pin"
tar -xf "$temp/sdk.tar" -C "$temp"
(cd "$temp" && git init -q && git apply --whitespace=nowarn "$work/../../apps/PressView/native.patch")
cp apps/PressView/{Enamel.beige,CMakeLists.txt,main.cpp,report.h,Manifest.h} kit/SheepKit/{LabSave,PressReview}.h "$work/PressView/"
cp tools/converted.sh "$work/"
swift "$temp/Tools/classicui2rez.swift" "$work/PressView/Enamel.beige" "$work/PressView/Generated/PressView.r" --header "$work/PressView/Generated/ResourceIDs.h"
cat apps/PressView/Icons.r >> "$work/PressView/Generated/PressView.r"
docker run --rm --pull=never --platform linux/amd64 --network=none -v "$work:/work" -v "$temp:/work/sdk:ro" -w /work "$(cat tools/retro68.lock)" sh -ec '
 cmake -S PressView -B ppc -DCLASSIC_SWIFT_EXECUTABLE=/work/converted.sh -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake -DCMAKE_BUILD_TYPE=Release
 cmake --build ppc --parallel 3'
# Catch the SDK's constructor logging even when the linker completes.
python3 - "$work/ppc/PressView.bin" <<'PYTHON'
from pathlib import Path
import sys
if b'boot.log' in Path(sys.argv[1]).read_bytes():
    sys.exit('PressView includes startup file logging')
PYTHON
cp "$work/ppc/PressView.bin" build/
