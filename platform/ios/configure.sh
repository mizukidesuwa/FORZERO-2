#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
SDL=vendor/SDL3-3.4.18
if [ ! -f "$SDL/CMakeLists.txt" ]; then
    echo "9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3  vendor/SDL3-3.4.18.tar.gz" | shasum -a 256 -c -
    tar -xzf vendor/SDL3-3.4.18.tar.gz -C vendor
fi
case "${1-}" in
    --simulator) sdk=iphonesimulator; build=build-ios-simulator; shift ;;
    *) sdk=iphoneos; build=build-ios ;;
esac
cmake -G Xcode -S . -B "$build" -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_OSX_SYSROOT="$sdk" -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
    -DFORZERO_SDL_SOURCE="$PWD/$SDL" -DFORZERO_IOS_CONTENT="$PWD/content" "$@"
