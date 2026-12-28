set -eu
device=$(xcrun simctl list devices available -j | python3 -c 'import json,sys; print(next(d["udid"] for k,v in json.load(sys.stdin)["devices"].items() if "iOS-18" in k for d in v if "iPhone" in d["name"]))')
xcrun simctl boot "$device"
cat > gpu.mm <<'EOF'
#import <Metal/Metal.h>
int main() { @autoreleasepool {
auto d=MTLCreateSystemDefaultDevice();
printf("GPU %s tier %lu family",d.name.UTF8String,(unsigned long)d.readWriteTextureSupport);
for(int i:{1001,1002,1003,1004,1005,1006,1007,1008,2001,2002,3001,3002,3003,5001}) printf(" %d=%d",i,[d supportsFamily:(MTLGPUFamily)i]);
puts(""); }}
EOF
xcrun --sdk iphonesimulator clang++ -std=c++20 -include initializer_list -target arm64-apple-ios16.3-simulator -fobjc-arc gpu.mm -framework Foundation -framework Metal -o gpu
xcrun simctl spawn "$device" "$PWD/gpu"
sdk="$PWD/vendor/fsr31/sdk"
xcrun --sdk iphonesimulator clang++ -std=c++20 -target arm64-apple-ios16.3-simulator -DNDEBUG -O2 -fobjc-arc -include vendor/fsr31/compat.h -Ivendor/fsr31/metal -I"$sdk/include" -I"$sdk/src/shared" -I"$sdk/src/components/fsr3upscaler" -I"$sdk/src/backends/shared" src/fsr31/metal/{example,ffx31_metal}.mm "$sdk"/src/shared/{ffx_assert,ffx_object_management,ffx_breadcrumbs_list,ffx_message}.cpp "$sdk"/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp -framework Foundation -framework Metal -o sample
SIMCTL_CHILD_MTL_DEBUG_LAYER=1 xcrun simctl spawn "$device" "$PWD/sample"
