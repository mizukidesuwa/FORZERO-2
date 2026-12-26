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
for map in tai-tam-tuk bloomsbury yuehai shunde shunde2 gdut zzu whut; do
    test -s "$app/content/assets/maps/$map/scene.fztr" || {
        echo "Missing transfer cache: $map/scene.fztr"
        exit 1
    }
done
xcrun simctl install "$device" "$app"
data=$(xcrun simctl get_app_container "$device" "$bundle" data)
report=$(mktemp -d "$PWD/$build/report.XXXXXXXX")
sandbox=$(mktemp -d "$data/tmp/ride.XXXXXXXX")
echo "Evidence in $report"

run_check() {
    name=$1
    timeout=$2
    shift 2
    case_dir=$sandbox/$name
    mkdir "$case_dir"
    log=$case_dir/check.log
    launch=$(SIMCTL_CHILD_FORZERO_TEST_LOG="$log" xcrun simctl launch --terminate-running-process \
        "--stdout=$case_dir/stdout.log" "--stderr=$case_dir/stderr.log" "$device" "$bundle" \
        --no-audio "--save-dir=$case_dir/profiles" "--capture-dir=$case_dir" "$@")
    echo "$launch"
    pid=${launch##*: }
    n=0
    until test -f "$log" && grep -q '^FORZERO client completed result=' "$log"; do
        if test "$n" -ge "$timeout"; then
            echo "Timed out waiting for $name"
            break
        fi
        n=$((n+1))
        sleep 1
    done
    xcrun simctl terminate "$device" "$bundle" || true
    mkdir "$report/$name"
    # check.log contains cout only. SDL_Log (including GPU cache loads and
    # failures) is also routed to the simulator's native logging system.
    case "$pid" in
        ''|*[!0-9]*) echo "Cannot identify simulator log process: $launch" ;;
        *) xcrun simctl spawn "$device" log show --style compact --info --debug \
            --last "$((n+60))s" --predicate "processIdentifier == $pid" \
            > "$case_dir/simulator.log" 2>&1 || true ;;
    esac
    cp "$case_dir"/*.log "$report/$name/" 2>/dev/null || true
    cp "$case_dir"/*.bmp "$report/$name/" 2>/dev/null || true
    if ! test -f "$log" || ! grep -q '^FORZERO client completed result=0$' "$log"; then
        echo "Check failed. Inspect $report/$name and Console for $bundle"
        exit 1
    fi
    if ! check_evidence "$name" "$report/$name"; then
        echo "Check evidence incomplete. Inspect $report/$name"
        exit 1
    fi
    echo "OK $name"
}

check_evidence() {
    case "$1" in
        exploration)
            grep -Fq '[PASS] SDL free discovery, collection, speed challenge and retry' "$2/check.log" &&
                test -s "$2/03-collection.bmp" && test -s "$2/06-result.bmp"
            return $? ;;
        visual-ride) expected=whut ;;
        visual-recovery) expected='tai-tam-tuk bloomsbury tai-tam-tuk yuehai bloomsbury yuehai bloomsbury yuehai yuehai' ;;
        visual-eight-maps) expected='tai-tam-tuk shunde shunde2 gdut zzu whut bloomsbury yuehai shunde' ;;
        *) return 0 ;;
    esac
    # Retain each complete source rather than concatenating asynchronous logs
    # into an apparently ordered sequence. Some SDL builds log to stderr.
    history_active=no
    for native in "$2/simulator.log" "$2/stderr.log"; do
        test -f "$native" || continue
        if grep -Eq 'Transfer (cache (unavailable|inactive)|texture unavailable|visibility staging unavailable)|Temporal (filter|history) unavailable' "$native"; then
            echo "Requested graphics feature unavailable in $native"
            return 1
        fi
        if grep -Fq 'Temporal history active:' "$native"; then
            history_active=yes
        fi
    done
    if test "$history_active" != yes; then
        echo "Temporal history reuse signal missing"
        return 1
    fi
    for native in "$2/simulator.log" "$2/stderr.log"; do
        test -f "$native" || continue
        if awk -v expected="$expected" -v recovery="$1" '
            BEGIN { count=split(expected,maps," "); next_map=1 }
            /=== THREE-MAP VERIFICATION PASSED ===/ { passed=1 }
            /Transfer cache ready: / {
                map=$0; sub(/^.*Transfer cache ready: /,"",map); sub(/[^a-zA-Z0-9_-].*$/,"",map)
                if (map==maps[next_map]) ++next_map
                if (passed && map=="yuehai") reloaded=1
            }
            END { exit !(next_map>count && (recovery!="visual-recovery" || reloaded)) }
        ' "$native"; then
            case "$1" in
                visual-ride)
                    awk '/^\[AVENUE\] travel=/ { sub(/^.*travel=/,"",$0); if ($0+0>=1 || $0+0<=-1) moving=1 } END { exit !moving }' "$2/check.log" ;;
                visual-recovery) grep -Fq '[PASS] Device recreation rebuilt HUD and gate buffers exactly once' "$2/check.log" ;;
                visual-eight-maps) grep -Fq '[VERIFY-EIGHT-MAPS] PASS' "$2/check.log" ;;
            esac
            return $?
        fi
    done
    echo "Transfer cache sequence missing: $expected"
    return 1
}

run_visual_check() {
    run_check "$@" --quality=standard --sky-lighting --surface-response --transfer-lighting \
        --motion-filter --temporal --place-dressing
}

run_check ride 240 --verify-ride-ui
run_check environment 240 --verify-environment --sky=showers --time=20:00
run_check storage 240 --verify-storage
run_check maps 240 --verify-eight-maps --weather=rain --ride-frames=32
run_check scenery 240 --verify-scenery
run_check lab 240 --verify-trail-lab --map=bloomsbury
run_check trail-assembly 240 --verify-trail-assembly --map=bloomsbury
run_check workshop 240 --verify-workshop --map=bloomsbury
run_check story 240 --verify-story --map=whut
run_check skin 240 --verify-skin --map=bloomsbury
run_check exploration 240 --verify-explore --map=bloomsbury
run_visual_check visual-recovery 480 --verify-three-maps --ride-frames=36
run_visual_check visual-ride 600 --verify-perf-ride --map=whut
run_visual_check visual-eight-maps 480 --verify-eight-maps --weather=rain --ride-frames=32
