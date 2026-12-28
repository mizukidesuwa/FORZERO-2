#!/bin/sh
# On Apple Silicon, verify the real backend independently of SDL and the game.
set -eu
cd "$(dirname "$0")/../.."
sdk="$PWD/vendor/fsr31"
out="$PWD/build-metal-check"
mkdir -p "$out"
set -- "$sdk"/metal/*.metal
test "$#" -eq 11
for src do
    name=$(basename "$src" .metal)
    echo "Checking $name"
    xcrun -sdk iphoneos metal -std=ios-metal2.4 -c "$src" -o "$out/$name.air"
done
cmake -S src/fsr31/metal -B "$out" -DCMAKE_BUILD_TYPE=Release \
    -DFORZERO_FSR31_DIR="$sdk" -DBUILD_TESTING=ON
cmake --build "$out" --parallel 3
MTL_DEBUG_LAYER=1 ctest --test-dir "$out" -V --no-tests=error
