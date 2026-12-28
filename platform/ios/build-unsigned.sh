#!/bin/sh
# Run in an extracted iOS kit. Keep the same client, shaders and assets for
# both SDKs. An unsigned device bundle still requires developer signing.
set -eu
cd "$(dirname "$0")/../.."
sdk=${1-}
case "$sdk" in
    iphoneos) build=build-ios; set -- ;;
    iphonesimulator) build=build-ios-simulator; set -- --simulator ;;
    *) echo "Expected iphoneos or iphonesimulator" >&2; exit 2 ;;
esac

# Apple's libc++ requires iOS 16.3 for the floating-point std::to_chars
# overloads used for canonical JSON and skin data.
sh platform/ios/configure.sh "$@" -DCMAKE_OSX_DEPLOYMENT_TARGET=16.3 \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO \
    -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO \
    -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED=NO
cmake --build "$build" --target forzero_app --config Release --parallel 3 -- -quiet

app="$build/Release-$sdk/FORZERO 2.app"
binary="$app/FORZERO 2"
test -x "$binary"
plutil -lint "$app/Info.plist"
test "$(plutil -extract DTPlatformName raw "$app/Info.plist")" = "$sdk"
xcrun lipo "$binary" -verify_arch arm64
xcrun vtool -show-build "$binary"
test ! -e "$app/embedded.mobileprovision"
test ! -e "$app/_CodeSignature"
for map in tai-tam-tuk bloomsbury yuehai shunde shunde2 gdut zzu whut; do
    test -s "$app/content/assets/maps/$map/scene.fzmb"
    test -s "$app/content/assets/maps/$map/scene.fztr"
done
for shader in world.frag easu.frag rcas.frag; do
    test -s "$app/content/shaders/$shader.msl"
done
if test -f vendor/fsr31/metal/ffx31_msl.h; then
    for shader in velocity.frag object_velocity.frag object_velocity.vert rain_response.frag; do
        test -s "$app/content/shaders/$shader.msl"
    done
    test -s "$app/content/licenses/fsr31.txt"
    LC_ALL=C grep -aF 'FSR 3.1 active:' "$binary" >/dev/null
    LC_ALL=C grep -aF 'FSR frame generation active:' "$binary" >/dev/null
fi
while IFS= read -r path; do
    cmp "content/$path" "$app/content/$path"
done < content/index.txt
archive="$build/FORZERO-2-$sdk-arm64-unsigned.zip"
ditto -c -k --keepParent "$app" "$archive"
unzip -tq "$archive"
shasum -a 256 "$archive"
