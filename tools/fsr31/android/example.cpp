// Native offscreen example. No SDL, swapchain or game data.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ffx31_android.h>
#include <vector>
#include <cmath>

#define OK(x)                                                                                                \
    do {                                                                                                     \
        int err = (int)(x);                                                                                  \
        if (err) {                                                                                           \
            printf("error %x at line %d in %s\n", err, __LINE__, #x);                                        \
            exit(1);                                                                                         \
        }                                                                                                    \
    } while (0)
#ifdef FZ_FSR31_GPU_TIMING
constexpr bool timing = true;
constexpr uint32_t W = 1592, H = 1112, U = 2388, V = 1668;
#else
constexpr bool timing = false;
constexpr uint32_t W = 320, H = 192, U = 480, V = 288;
#endif
constexpr VkDeviceSize N = W * H * 4, M = U * V * 4;
VkDevice device;
VkPhysicalDevice physical;
VkCommandBuffer cb;
constexpr VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
void barrier(VkImage image, VkImageLayout from, VkImageLayout to,
             VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = from;
    b.newLayout = to;
    b.image = image;
    b.subresourceRange = all;
    b.subresourceRange.aspectMask = aspect;
    b.dstQueueFamilyIndex = b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.srcAccessMask = from == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &b);
}
VkDeviceMemory alloc(VkMemoryRequirements req, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties prop;
    vkGetPhysicalDeviceMemoryProperties(physical, &prop);
    for (uint32_t i = 0; i < prop.memoryTypeCount; ++i)
        if ((req.memoryTypeBits & (1 << i)) && (prop.memoryTypes[i].propertyFlags & flags) == flags) {
            VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, req.size, i};
            VkDeviceMemory m;
            OK(vkAllocateMemory(device, &a, nullptr, &m));
            return m;
        }
    puts("no memory type");
    exit(2);
}
struct Tex {
    VkImage image;
    VkDeviceMemory mem;
    Ffx31Image ffx;
    Tex(VkFormat format, uint32_t w, uint32_t h, bool write) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.extent = {w, h, 1};
        ci.format = format;
        ci.mipLevels = ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.usage =
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (write)
            ci.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
        OK(vkCreateImage(device, &ci, nullptr, &image));
        VkMemoryRequirements r;
        vkGetImageMemoryRequirements(device, image, &r);
        mem = alloc(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        OK(vkBindImageMemory(device, image, mem, 0));
        ffx = {image, ci};
    }
    void release() {
        vkDestroyImage(device, image, nullptr);
        vkFreeMemory(device, mem, nullptr);
    }
};
// Only the standalone diagnostic inserts timestamps. The SDK emits these
// eight dispatches in a fixed order with RCAS enabled (3.1.4, no debug view).
constexpr unsigned stages = 8, queryCount = 2 * stages + 2;
static VkQueryPool queries;
static void timestamp(VkCommandBuffer buf, unsigned index) {
    vkCmdWriteTimestamp(buf, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries, index);
    // Keep subsequent dispatches from starting before this marker. This
    // deliberately serializes the diagnostic, without a per-pass CPU wait.
    vkCmdPipelineBarrier(buf, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         0, 0, nullptr, 0, nullptr, 0, nullptr);
}

int calls;
VKAPI_ATTR void VKAPI_CALL dispatch(VkCommandBuffer buf, uint32_t x, uint32_t y, uint32_t z) {
    if (timing) {
        constexpr uint32_t tiles[stages] = {8, 64, 64, 16, 8, 8, 8, 16};
        if (calls >= int(stages)) exit(11);
        const uint32_t tile = tiles[calls];
        if (z != 1 || x != ((calls < 6 ? W : U) + tile - 1) / tile ||
            y != ((calls < 6 ? H : V) + tile - 1) / tile) {
            printf("Unexpected dispatch %d: %u %u %u\n", calls, x, y, z);
            exit(11);
        }
        timestamp(buf, 2 * calls + 1);
    } else {
        printf(" dispatch %d %u %u %u\n", calls + 1, x, y, z);
    }
    vkCmdDispatch(buf, x, y, z);
    ++calls;
    if (timing) timestamp(buf, 2 * calls);
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL getAddr(VkDevice d, const char* name) {
    if (!strcmp(name, "vkCmdDispatch"))
        return (PFN_vkVoidFunction)dispatch;

    return vkGetDeviceProcAddr(d, name);
}
// Normally two four-frame sweeps, adding RCAS after a history reset.
// The timing run keeps RCAS enabled throughout one continuous sweep.
// Split the scene into red and blue surfaces, translated by two input
// pixels per step, with a finer moving pattern in the green channel.
void fill(uint8_t* cpu, const Ffx31Frame& d, unsigned step) {
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            int k = y * W + x;
            float u = x + .5f - d.jitter_x - 2 * (step), v = y + .5f - d.jitter_y;
            bool left = u < W * .5f;
            cpu[k * 4] = left ? 225 : 32;
            cpu[k * 4 + 1] = (((int)(u / 13) ^ (int)(v / 13)) & 1) ? 140 : 60;
            cpu[k * 4 + 2] = left ? 32 : 225;
            cpu[k * 4 + 3] = 255;
            ((float*)(cpu + N))[k] = left ? .05f : .01f;
            // R16G16_SFLOAT (-2, 0) for previous-current in render pixels.
            ((uint32_t*)(cpu + 2 * N))[k] = d.reset ? 0 : 0xc000;
        }
    memset(cpu + 3 * N, 0, M);
}

void check_frame(const uint8_t* dst, unsigned f, bool interpolated = false) {
    char path[48];
    snprintf(path, sizeof(path), "%s%u.rgba", interpolated ? "fg" : "out", f);
    FILE* file = fopen(path, "wb");
    if (!file || fwrite(dst, 1, M, file) != M || fclose(file))
        exit(6);
    const unsigned step = timing ? f : f % 4;
    int good = 0;
    double boundary = 0;
    for (uint32_t y = 0; y < V; y++)
        for (uint32_t x = 0; x < U; x++) {
            auto px = dst + 4 * (y * U + x);
            if (px[0] > px[2])
                boundary += 1.0 / V;
            if ((x < U / 2 + 3 * step ? (px[0] > 180 && px[2] < 75) : (px[2] > 180 && px[0] < 75)) &&
                px[1] > 20 && px[1] < 180)
                ++good;
        }
    double expected = U * .5 + 3 * step;
    if (interpolated && f % 4) expected -= 1.5;
    printf("%s frame=%u calls=%d valid=%d/%u red-width=%.2f expected=%.2f\n",
           interpolated ? "FG" : "SR", f, calls, good, U * V, boundary,
           expected);
    // A 1px midpoint tolerance rejects either endpoint of a 3px movement.
    const int expectedCalls = interpolated ? (f % 4 ? 34 : 29) : 7 + (timing || f >= 4);
    if (calls != expectedCalls || good < U * V * .98 ||
        fabs(boundary - expected) > (interpolated ? 1 : 2))
        exit(7);
}

int main() {
    setbuf(stdout, nullptr);
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo = &app;
    VkInstance ins;
    OK(vkCreateInstance(&ic, nullptr, &ins));
    uint32_t n = 1;
    OK(vkEnumeratePhysicalDevices(ins, &n, &physical));
    if (!n)
        return 2;
    VkPhysicalDeviceSubgroupProperties sg{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sg};
    vkGetPhysicalDeviceProperties2(physical, &props);
    VkPhysicalDeviceFeatures ft;
    vkGetPhysicalDeviceFeatures(physical, &ft);
    auto& pr = props.properties;
    printf("%s Vulkan %d.%d group=%d operations=%x extended=%d writeNoFormat=%d invocations=%d\n",
           pr.deviceName, VK_VERSION_MAJOR(pr.apiVersion), VK_VERSION_MINOR(pr.apiVersion), sg.subgroupSize,
           sg.supportedOperations, ft.shaderStorageImageExtendedFormats,
           ft.shaderStorageImageWriteWithoutFormat, pr.limits.maxComputeWorkGroupInvocations);
    if (!ft.shaderStorageImageExtendedFormats || !ft.shaderStorageImageWriteWithoutFormat ||
        !(sg.supportedOperations & VK_SUBGROUP_FEATURE_QUAD_BIT) ||
        pr.limits.maxComputeWorkGroupInvocations < 256)
        return 3;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
    std::vector<VkQueueFamilyProperties> qf(n);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, qf.data());
    constexpr auto required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    uint32_t i = 0;
    for (; i < n; ++i)
        if ((qf[i].queueFlags & required) == required)
            break;
    if (i == n)
        return 4;
    float priority = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, i, 1, &priority};
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.queueCreateInfoCount = 1;
    dc.pQueueCreateInfos = &qi;
    VkPhysicalDeviceFeatures features{};
    features.shaderStorageImageExtendedFormats = features.shaderStorageImageWriteWithoutFormat = 1;
    dc.pEnabledFeatures = &features;
    OK(vkCreateDevice(physical, &dc, nullptr, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, i, 0, &queue);
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                               VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, i};
    VkCommandPool pool;
    OK(vkCreateCommandPool(device, &pc, nullptr, &pool));
    VkCommandBufferAllocateInfo ac{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool,
                                   VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    OK(vkAllocateCommandBuffers(device, &ac, &cb));

    Ffx31* fsr = nullptr;
    if (ffx31_create(&fsr, device, physical, getAddr, 0, H, U, V) == 0 || fsr)
        return 8;
    puts("ContextCreate");
    OK(ffx31_create(&fsr, device, physical, getAddr, W, H, U, V));
    puts("context created");
    Ffx31Fg* fg = nullptr;
    const unsigned bits = qf[i].timestampValidBits;
    const double period = pr.limits.timestampPeriod;
    if (timing) {
        printf("GPU timing %ux%u -> %ux%u FG=off RCAS=0.35 valid_bits=%u period_ns=%g\n",
               W, H, U, V, bits, period);
        if (!bits || bits > 64 || !std::isfinite(period) || period <= 0) return 12;
        VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = queryCount;
        OK(vkCreateQueryPool(device, &info, nullptr, &queries));
    } else {
        OK(ffx31_fg_create(&fg, device, physical, getAddr, W, H, U, V));
        puts("frame generation context created");
    }

    Tex color(VK_FORMAT_R8G8B8A8_UNORM, W, H, false), depth(VK_FORMAT_D32_SFLOAT, W, H, false),
        mv(VK_FORMAT_R16G16_SFLOAT, W, H, false);
    Tex mask(VK_FORMAT_R8_UNORM, W, H, false), out(VK_FORMAT_R8G8B8A8_UNORM, U, V, true);
    Tex middle(VK_FORMAT_R8G8B8A8_UNORM, U, V, true);
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = N * 3 + 2 * M;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buf;
    OK(vkCreateBuffer(device, &bi, nullptr, &buf));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buf, &req);
    auto mem = alloc(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    OK(vkBindBufferMemory(device, buf, mem, 0));
    void* mapped;
    OK(vkMapMemory(device, mem, 0, VK_WHOLE_SIZE, 0, &mapped));
    auto cpu = (uint8_t*)mapped;

    constexpr unsigned frames = timing ? 80 : 8;
    for (unsigned f = 0; f < frames; f++) {
        calls = 0;
        Ffx31Frame d{};
        d.color = color.ffx;
        d.depth = depth.ffx;
        d.velocity = mv.ffx;
        d.output = out.ffx;
        if (f >= 2)
            d.reactive = mask.ffx;
        d.sharpness = timing || f >= 4 ? .35f : 0.f;
        d.elapsed_ms = 16.66f;
        d.reset = timing ? f == 0 : f % 4 == 0;
        d.near_z = .1f;
        d.far_z = 1000;
        d.vertical_radians = 1;
        // First four Halton(2,3) offsets centered around zero.
        constexpr float jx[]{0, -.25f, .25f, -.375f}, jy[]{-1.f / 6, 1.f / 6, -7.f / 18, -1.f / 18};
        d.jitter_x = jx[f % 4];
        d.jitter_y = jy[f % 4];
        fill(cpu, d, timing ? f : f % 4);

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        OK(vkBeginCommandBuffer(cb, &begin));
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {W, H, 1};
        for (auto t : {&color, &depth, &mv}) {
            region.imageSubresource.aspectMask =
                (t == &depth) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
            barrier(t->image, f ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region.imageSubresource.aspectMask);
            vkCmdCopyBufferToImage(cb, buf, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            barrier(t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    region.imageSubresource.aspectMask);
            region.bufferOffset += N;
        }
        if (!f) {
            barrier(out.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            barrier(middle.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            barrier(mask.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkClearColorValue clear{};
            vkCmdClearColorImage(cb, mask.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &all);
            barrier(mask.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        if (!f) {
            auto bad = d;
            bad.color = {};
            if (!ffx31_dispatch(fsr, cb, &bad))
                return 9;
        }

        if (timing) {
            vkCmdResetQueryPool(cb, queries, 0, queryCount);
            timestamp(cb, 0);
        }
        OK(ffx31_dispatch(fsr, cb, &d));
        if (timing) {
            if (calls != int(stages)) return 13;
            timestamp(cb, queryCount - 1);
        }
        const int srCalls = calls;
        calls = 0;
        if (!timing) {
            barrier(out.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if (!f && !ffx31_fg_dispatch(fg, cb, &d)) return 10;
            d.color = out.ffx;
            d.output = middle.ffx;
            OK(ffx31_fg_dispatch(fg, cb, &d));
        }
        barrier(out.image, timing ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        region.imageExtent = {U, V, 1};
        vkCmdCopyImageToBuffer(cb, out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &region);
        barrier(out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
        if (!timing) {
            region.bufferOffset += M;
            barrier(middle.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            vkCmdCopyImageToBuffer(cb, middle.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &region);
            barrier(middle.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
        }
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0,
                             nullptr, 0, nullptr);
        OK(vkEndCommandBuffer(cb));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cb;
        OK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
        OK(vkQueueWaitIdle(queue));
        if (timing) {
            uint64_t ticks[queryCount];
            OK(vkGetQueryPoolResults(device, queries, 0, queryCount, sizeof(ticks), ticks,
                                     sizeof(uint64_t), VK_QUERY_RESULT_64_BIT));
            const uint64_t maskBits = UINT64_MAX >> (64 - bits);
            auto ms = [&](unsigned a, unsigned b) { return ((ticks[b] - ticks[a]) & maskBits) * period * 1e-6; };
            printf("GPU_MS %u %.9f", f, ms(0, queryCount - 1));
            for (unsigned s = 0; s < stages; ++s)
                printf(" %.9f", ms(2 * s + 1, 2 * s + 2));
            puts("");
            if (f + 1 < frames) continue;
        } else {
            check_frame(cpu + 3 * N + M, f, true);
        }
        calls = srCalls;
        check_frame(cpu + 3 * N, f);
    }
    if (timing) vkDestroyQueryPool(device, queries, nullptr);
    else ffx31_fg_destroy(fg);
    ffx31_destroy(fsr);
    for (auto t : {&color, &depth, &mv, &mask, &out, &middle})
        t->release();
    vkUnmapMemory(device, mem);
    vkDestroyBuffer(device, buf, nullptr);
    vkFreeMemory(device, mem, nullptr);
    vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroyInstance(ins, nullptr);
    puts("PASS");
    return 0;
}
