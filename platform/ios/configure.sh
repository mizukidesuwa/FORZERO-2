#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
SDL=vendor/SDL3-3.4.18
if [ ! -f "$SDL/CMakeLists.txt" ]; then
    echo "9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3  vendor/SDL3-3.4.18.tar.gz" | shasum -a 256 -c -
    tar -xzf vendor/SDL3-3.4.18.tar.gz -C vendor
fi
case "${1-}" in
    --mac-check) sdk=macosx; build=build-metal-client; shift ;;
    --simulator) sdk=iphonesimulator; build=build-ios-simulator; shift ;;
    *) sdk=iphoneos; build=build-ios ;;
esac
provider=
if [ -f vendor/fsr31/metal/ffx31_msl.h ]; then
    python3 tools/fsr31/metal/patch_sdl.py "$SDL"
    provider="$PWD/vendor/fsr31"
fi
if [ "$sdk" = macosx ]; then
    test -n "$provider"
    exec cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
        -DFORZERO_REQUIRE_GAME=ON -DFORZERO_FSR31_DIR="$provider" \
        -DFORZERO_SDL_SOURCE="$PWD/$SDL" -DFORZERO_IOS_CONTENT="$PWD/content" "$@"
fi
cmake -G Xcode -S . -B "$build" -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_OSX_SYSROOT="$sdk" -DCMAKE_OSX_DEPLOYMENT_TARGET=16.3 \
    -DFORZERO_FSR31_DIR="$provider" \
    -DFORZERO_SDL_SOURCE="$PWD/$SDL" -DFORZERO_IOS_CONTENT="$PWD/content" "$@"
