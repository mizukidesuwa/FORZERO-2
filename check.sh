set -eu
base=vendor/fsr31
for src in "$base"/metal/*.metal; do
  echo "$src"
  xcrun -sdk iphoneos metal -std=ios-metal2.4 -c "$src" -o shader.air
done
for src in "$base"/sdk/src/components/fsr3upscaler/*.cpp "$base"/sdk/src/shared/*.cpp; do
  xcrun -sdk iphoneos clang++ -std=c++20 -target arm64-apple-ios16.3 -include "$base/compat.h" -I"$base/sdk/include" -I"$base/sdk/src/shared" -DNDEBUG -fsyntax-only "$src"
done
