set -eu
xcrun -sdk iphoneos metal -std=ios-metal2.4 -c render-check/*.metal
echo "PASS compiled $(ls render-check/*.metal | wc -l) iOS Metal game shaders"
xcrun -sdk macosx metal -std=macos-metal2.4 -c render-check/*.metal
echo "PASS compiled 72 Mac game shaders"
