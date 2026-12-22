#!/bin/sh
# Run on a Mac with an already booted simulator and a dedicated development ID.
# SDL_main returning on iOS does not terminate UIKit, so observe our own result.
set -eu
cd "$(dirname "$0")/../.."
device="${1-booted}"
bundle=org.forzero.ride.simcheck
build=build-ios-simulator
sh platform/ios/configure.sh --simulator -DFORZERO_BUNDLE_ID="$bundle"
cmake --build "$build" --target forzero_app --config Release --parallel
app="$build/Release-iphonesimulator/FORZERO 2.app"
test -d "$app"
test -f "$app/content/shaders/world.frag.msl"
test -f "$app/content/assets/maps/tai-tam-tuk/scene.fzmb"
test -f "$app/content/assets/garage/red.fzpt"
xcrun simctl install "$device" "$app"
data=$(xcrun simctl get_app_container "$device" "$bundle" data)
report=$(mktemp -d "$PWD/$build/report.XXXXXXXX")
sandbox=$(mktemp -d "$data/tmp/ride.XXXXXXXX")
echo "Evidence in $report"

run_check() {
    name=$1
    shift
    case_dir=$sandbox/$name
    mkdir "$case_dir"
    log=$case_dir/check.log
    SIMCTL_CHILD_FORZERO_TEST_LOG="$log" xcrun simctl launch --terminate-running-process "$device" "$bundle" \
        --no-audio "--save-dir=$case_dir/profiles" "--capture-dir=$case_dir" "$@"
    n=0
    until test -f "$log" && grep -q '^FORZERO client completed result=' "$log"; do
        if test "$n" -ge 240; then
            echo "Timed out waiting for $name"
            break
        fi
        n=$((n+1))
        sleep 1
    done
    xcrun simctl terminate "$device" "$bundle" || true
    mkdir "$report/$name"
    cp "$case_dir"/*.log "$report/$name/" 2>/dev/null || true
    cp "$case_dir"/*.bmp "$report/$name/" 2>/dev/null || true
    if ! test -f "$log" || ! grep -q '^FORZERO client completed result=0$' "$log"; then
        echo "Check failed. Inspect $report/$name and Console for $bundle"
        exit 1
    fi
    echo "OK $name"
}

run_check ride --verify-ride-ui
run_check environment --verify-environment --sky=showers --time=20:00
run_check storage --verify-storage
run_check maps --verify-eight-maps --weather=rain --ride-frames=32
run_check scenery --verify-scenery
run_check lab --verify-trail-lab --map=bloomsbury
run_check trail-assembly --verify-trail-assembly --map=bloomsbury
run_check workshop --verify-workshop --map=bloomsbury
run_check story --verify-story --map=whut
run_check skin --verify-skin --map=bloomsbury
