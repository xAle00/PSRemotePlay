// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "framegen.h"

#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

#if !CHIAKI_ENABLE_NV_FRAMEGEN

struct NvFrameGen::Private {};

std::unique_ptr<NvFrameGen> NvFrameGen::create(pl_log, pl_vulkan)
{
    qCWarning(chiakiGui) << "Frame generation: built without VK_NV_optical_flow support";
    return nullptr;
}

NvFrameGen::NvFrameGen(std::unique_ptr<Private> d) : d(std::move(d)) {}
NvFrameGen::~NvFrameGen() = default;
bool NvFrameGen::process(const struct pl_frame &, struct pl_frame *) { return false; }
void NvFrameGen::reset() {}
bool NvFrameGen::healthy() const { return false; }

#else

#include <chiaki/time.h>

extern "C" {
#include <libplacebo/dispatch.h>
#include <libplacebo/shaders/custom.h>
}

#include <QByteArray>

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace {

constexpr int kMaxPlanes = 4;
constexpr uint64_t kGpuTimeoutNs = 100ull * 1000 * 1000;

#define FRAMEGEN_DEVICE_FUNCS(X) \
    X(vkGetDeviceQueue) \
    X(vkCreateImage) \
    X(vkDestroyImage) \
    X(vkGetImageMemoryRequirements) \
    X(vkAllocateMemory) \
    X(vkFreeMemory) \
    X(vkBindImageMemory) \
    X(vkCreateImageView) \
    X(vkDestroyImageView) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkCmdPipelineBarrier2) \
    X(vkCmdCopyImage) \
    X(vkQueueSubmit2) \
    X(vkWaitSemaphores) \
    X(vkCreateOpticalFlowSessionNV) \
    X(vkDestroyOpticalFlowSessionNV) \
    X(vkBindOpticalFlowSessionImageNV) \
    X(vkCmdOpticalFlowExecuteNV)

struct DeviceFuncs {
#define X(name) PFN_##name name = nullptr;
    FRAMEGEN_DEVICE_FUNCS(X)
#undef X
};

struct OwnImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

struct Semaphore {
    VkSemaphore sem = VK_NULL_HANDLE;
    uint64_t value = 0;
};

// A flow field: written by the optical flow engine in S10.5, then copied to an
// SNORM image of the same texel size that libplacebo can sample and filter.
struct FlowField {
    OwnImage output;
    OwnImage sampled;
    pl_tex tex = nullptr;
    Semaphore held;
    bool released_to_placebo = false;
};

// Shared by every plane: copies a texture, optionally rescaling the values.
const char *const kCopyBody =
    "vec2 uv = gl_FragCoord.xy / out_size;\n"
    "color = texture(src_tex, uv) * value_scale;\n";

// Flow vectors are in luma pixels. The SNORM view of an S10.5 value v is
// v / 32767, and one pixel is v = 32.
const char *const kInterpolateHeader =
    "vec2 flow_at(sampler2D field, vec2 uv) {\n"
    "    return texture(field, uv * uv_to_flow).rg * (32767.0 / 32.0);\n"
    "}\n"
    // Find the position in one source frame whose motion, scaled by `amount`,
    // lands on `uv`. Damped fixed point iteration.
    "vec2 trace_back(sampler2D field, vec2 uv, float amount) {\n"
    "    vec2 p = uv - amount * flow_at(field, uv) * luma_texel;\n"
    "    for (int i = 0; i < 5; i++)\n"
    "        p = mix(p, uv - amount * flow_at(field, p) * luma_texel, 0.5);\n"
    "    return p;\n"
    "}\n"
    // Forward and backward vectors of a reliably tracked point cancel out.
    "float confidence(sampler2D field, sampler2D opposite, vec2 p) {\n"
    "    vec2 v = flow_at(field, p);\n"
    "    vec2 back = flow_at(opposite, p + v * luma_texel);\n"
    "    float err = length(v + back);\n"
    "    float sigma = 1.0 + 0.05 * length(v);\n"
    "    float c = exp(-err * err / (2.0 * sigma * sigma));\n"
    "    bool inside = all(greaterThanEqual(p, vec2(0.0))) &&\n"
    "                  all(lessThanEqual(p, vec2(1.0)));\n"
    "    return inside ? c : c * 0.01;\n"
    "}\n"
    "float max_abs(vec2 v) { return max(abs(v.x), abs(v.y)); }\n"
    // Largest difference between the two frames around a fixed position
    "float static_difference(vec2 uv) {\n"
    "    vec2 px = 1.0 / out_size;\n"
    "    float diff = 0.0;\n"
    "    for (int y = -1; y <= 1; y++) {\n"
    "        for (int x = -1; x <= 1; x++) {\n"
    "            vec2 p = uv + vec2(x, y) * px;\n"
    "            diff = max(diff, max_abs(texture(prev_tex, p).rg - texture(cur_tex, p).rg));\n"
    "        }\n"
    "    }\n"
    "    return diff * value_scale;\n"
    "}\n";

const char *const kInterpolateBody =
    "vec2 uv = gl_FragCoord.xy / out_size;\n"
    "vec2 q = trace_back(flow_fwd, uv, 0.5);\n"
    "vec2 r = trace_back(flow_bwd, uv, 0.5);\n"
    "float conf_prev = confidence(flow_fwd, flow_bwd, q);\n"
    "float conf_cur = confidence(flow_bwd, flow_fwd, r);\n"
    "vec4 from_prev = texture(prev_tex, q);\n"
    "vec4 from_cur = texture(cur_tex, r);\n"
    "float w_prev = conf_prev + 1e-4;\n"
    "float w_cur = conf_cur + 1e-4;\n"
    "vec4 warped = (from_prev * w_prev + from_cur * w_cur) / (w_prev + w_cur);\n"
    "vec4 nearest_real = texture(cur_tex, uv);\n"
    // Fall back to a real frame rather than ghosting when the motion estimate is
    // unusable: neither direction is consistent, or the two candidates disagree
    // and at least one is suspect (scene cuts, disocclusions).
    "float disagreement = max_abs(from_prev.rg - from_cur.rg) * value_scale;\n"
    "float unreliable = 1.0 - smoothstep(0.05, 0.35, max(conf_prev, conf_cur));\n"
    "float suspect = smoothstep(0.06, 0.20, disagreement) * (1.0 - min(conf_prev, conf_cur));\n"
    "vec4 result = mix(warped, nearest_real, max(unreliable, suspect));\n"
    // Pixels that didn't change (HUD, subtitles, menus) are never warped
    "float unchanged = 1.0 - smoothstep(1.5 / 255.0, 5.0 / 255.0, static_difference(uv));\n"
    "color = mix(result, nearest_real, unchanged);\n";

float colorValueScale(const struct pl_color_repr &repr)
{
    const int sample_depth = repr.bits.sample_depth;
    const int color_depth = repr.bits.color_depth;
    if (sample_depth <= 0 || color_depth <= 0)
        return 1.0f;
    const double sample_max = static_cast<double>((1ull << sample_depth) - 1);
    const double color_max = static_cast<double>(((1ull << color_depth) - 1) << repr.bits.bit_shift);
    return static_cast<float>(sample_max / color_max);
}

} // namespace

struct NvFrameGen::Private {
    pl_log log = nullptr;
    pl_vulkan vk = nullptr;
    pl_gpu gpu = nullptr;
    pl_dispatch dispatch = nullptr;
    DeviceFuncs fn;
    VkPhysicalDeviceMemoryProperties memory_props = {};
    VkPhysicalDeviceOpticalFlowPropertiesNV flow_props = {};

    uint32_t of_qf = 0;
    uint32_t gfx_qf = 0;
    VkQueue of_queue = VK_NULL_HANDLE;
    VkQueue gfx_queue = VK_NULL_HANDLE;
    // Our images are used by our two queues and, for the ones libplacebo wraps,
    // by every queue family libplacebo may submit to
    std::vector<uint32_t> sharing_families;

    VkCommandPool of_pool = VK_NULL_HANDLE;
    VkCommandPool gfx_pool = VK_NULL_HANDLE;
    VkCommandBuffer of_cmd = VK_NULL_HANDLE;
    VkCommandBuffer gfx_cmd = VK_NULL_HANDLE;

    Semaphore luma_held;
    Semaphore copy_done;
    Semaphore flow_done;
    // Host wait target for the most recent submission, before reusing anything
    VkSemaphore last_submit_sem = VK_NULL_HANDLE;
    uint64_t last_submit_value = 0;

    // Everything below depends on the video format
    int width = 0;
    int height = 0;
    int num_planes = 0;
    std::array<int, kMaxPlanes> plane_w = {};
    std::array<int, kMaxPlanes> plane_h = {};
    std::array<int, kMaxPlanes> plane_comps = {};
    int grid = 0;
    int flow_w = 0;
    int flow_h = 0;
    VkOpticalFlowSessionNV session = VK_NULL_HANDLE;
    pl_tex luma = nullptr;
    VkImage luma_image = VK_NULL_HANDLE;
    std::array<OwnImage, 2> flow_input;
    std::array<bool, 2> flow_input_initialized = {};
    FlowField fwd;
    FlowField bwd;
    bool flow_images_initialized = false;
    std::array<std::array<pl_tex, kMaxPlanes>, 2> history = {};
    std::array<pl_tex, kMaxPlanes> mid_planes = {};

    int slot = 0;
    bool have_previous = false;
    bool failed = false;
    // Format that failed to set up, so it isn't retried on every frame
    int rejected_width = 0;
    int rejected_height = 0;

    uint64_t stats_start_us = 0;
    int stats_frames = 0;
    uint64_t stats_cpu_us = 0;

    bool init();
    bool loadFunctions();
    bool createSemaphore(Semaphore &semaphore);
    bool createCommandBuffer(uint32_t qf, VkCommandPool &pool, VkCommandBuffer &cmd);
    bool createImage(OwnImage &out, VkFormat format, uint32_t w, uint32_t h,
                     VkImageUsageFlags usage, VkOpticalFlowUsageFlagsNV flow_usage);
    void destroyImage(OwnImage &image);
    bool createFlowField(FlowField &field);
    void destroyFlowField(FlowField &field);
    pl_tex createPlaneTexture(int w, int h, int comps, int depth, bool blit_src);
    bool matchesFormat(const struct pl_frame &frame) const;
    bool configure(const struct pl_frame &frame);
    void destroyResources();
    bool waitIdle();
    void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout, VkImageLayout new_layout,
                 VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                 VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access);
    void copyImage(VkCommandBuffer cmd, VkImage src, VkImageLayout src_layout, VkImage dst, int w, int h);
    bool copyPlane(pl_tex src, pl_tex dst, float scale);
    bool storeFrame(const struct pl_frame &frame);
    bool estimateMotion(bool run_flow);
    bool interpolate(float value_scale);
    bool fail(const char *what, VkResult result = VK_ERROR_UNKNOWN);
};

bool NvFrameGen::Private::fail(const char *what, VkResult result)
{
    qCCritical(chiakiGui) << "Frame generation disabled:" << what << "result=" << static_cast<int>(result);
    failed = true;
    return false;
}

bool NvFrameGen::Private::loadFunctions()
{
    auto get_device_proc = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vk->get_proc_addr(vk->instance, "vkGetDeviceProcAddr"));
    if (!get_device_proc)
        return false;
#define X(name) \
    fn.name = reinterpret_cast<PFN_##name>(get_device_proc(vk->device, #name)); \
    if (!fn.name) { \
        qCWarning(chiakiGui) << "Frame generation: missing Vulkan function" << #name; \
        return false; \
    }
    FRAMEGEN_DEVICE_FUNCS(X)
#undef X
    return true;
}

bool NvFrameGen::Private::init()
{
    bool has_extension = false;
    for (int i = 0; i < vk->num_extensions; i++) {
        if (!std::strcmp(vk->extensions[i], VK_NV_OPTICAL_FLOW_EXTENSION_NAME))
            has_extension = true;
    }
    if (!has_extension) {
        qCWarning(chiakiGui) << "Frame generation: VK_NV_optical_flow is not available (needs an NVIDIA RTX GPU)";
        return false;
    }

    bool has_feature = false;
    for (auto *next = reinterpret_cast<const VkBaseInStructure *>(vk->features); next; next = next->pNext) {
        if (next->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPTICAL_FLOW_FEATURES_NV
            && reinterpret_cast<const VkPhysicalDeviceOpticalFlowFeaturesNV *>(next)->opticalFlow)
            has_feature = true;
    }
    if (!has_feature) {
        qCWarning(chiakiGui) << "Frame generation: the opticalFlow device feature was not enabled";
        return false;
    }

    if (!loadFunctions())
        return false;

#define INSTANCE_FUNC(name) \
    auto name = reinterpret_cast<PFN_##name>(vk->get_proc_addr(vk->instance, #name)); \
    if (!name) \
        return false;
    INSTANCE_FUNC(vkGetPhysicalDeviceQueueFamilyProperties)
    INSTANCE_FUNC(vkGetPhysicalDeviceMemoryProperties)
    INSTANCE_FUNC(vkGetPhysicalDeviceProperties2)
#undef INSTANCE_FUNC

    flow_props = {};
    flow_props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPTICAL_FLOW_PROPERTIES_NV;
    VkPhysicalDeviceProperties2 props = {};
    props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props.pNext = &flow_props;
    vkGetPhysicalDeviceProperties2(vk->phys_device, &props);
    if (!flow_props.bidirectionalFlowSupported) {
        qCWarning(chiakiGui) << "Frame generation: bidirectional optical flow is not supported";
        return false;
    }

    uint32_t family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vk->phys_device, &family_count, nullptr);
    std::vector<VkQueueFamilyProperties> families(family_count);
    vkGetPhysicalDeviceQueueFamilyProperties(vk->phys_device, &family_count, families.data());
    int found = -1;
    for (uint32_t i = 0; i < family_count; i++) {
        if (families[i].queueFlags & VK_QUEUE_OPTICAL_FLOW_BIT_NV) {
            found = static_cast<int>(i);
            break;
        }
    }
    if (found < 0) {
        qCWarning(chiakiGui) << "Frame generation: no optical flow queue family";
        return false;
    }
    of_qf = static_cast<uint32_t>(found);
    gfx_qf = vk->queue_graphics.index;
    fn.vkGetDeviceQueue(vk->device, of_qf, 0, &of_queue);
    fn.vkGetDeviceQueue(vk->device, gfx_qf, 0, &gfx_queue);

    sharing_families = { of_qf, gfx_qf,
                         static_cast<uint32_t>(vk->queue_compute.index),
                         static_cast<uint32_t>(vk->queue_transfer.index) };
    std::sort(sharing_families.begin(), sharing_families.end());
    sharing_families.erase(std::unique(sharing_families.begin(), sharing_families.end()), sharing_families.end());

    vkGetPhysicalDeviceMemoryProperties(vk->phys_device, &memory_props);

    dispatch = pl_dispatch_create(log, gpu);
    if (!dispatch)
        return false;

    return createCommandBuffer(of_qf, of_pool, of_cmd)
        && createCommandBuffer(gfx_qf, gfx_pool, gfx_cmd)
        && createSemaphore(luma_held)
        && createSemaphore(copy_done)
        && createSemaphore(flow_done)
        && createSemaphore(fwd.held)
        && createSemaphore(bwd.held);
}

bool NvFrameGen::Private::createSemaphore(Semaphore &semaphore)
{
    struct pl_vulkan_sem_params params = {};
    params.type = VK_SEMAPHORE_TYPE_TIMELINE;
    semaphore.sem = pl_vulkan_sem_create(gpu, &params);
    semaphore.value = 0;
    return semaphore.sem != VK_NULL_HANDLE;
}

bool NvFrameGen::Private::createCommandBuffer(uint32_t qf, VkCommandPool &pool, VkCommandBuffer &cmd)
{
    VkCommandPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = qf;
    if (fn.vkCreateCommandPool(vk->device, &pool_info, nullptr, &pool) != VK_SUCCESS)
        return false;
    VkCommandBufferAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc_info.commandPool = pool;
    alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc_info.commandBufferCount = 1;
    return fn.vkAllocateCommandBuffers(vk->device, &alloc_info, &cmd) == VK_SUCCESS;
}

bool NvFrameGen::Private::createImage(OwnImage &out, VkFormat format, uint32_t w, uint32_t h,
                                      VkImageUsageFlags usage, VkOpticalFlowUsageFlagsNV flow_usage)
{
    VkOpticalFlowImageFormatInfoNV flow_info = {};
    flow_info.sType = VK_STRUCTURE_TYPE_OPTICAL_FLOW_IMAGE_FORMAT_INFO_NV;
    flow_info.usage = flow_usage;

    VkImageCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.pNext = flow_usage ? &flow_info : nullptr;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = { w, h, 1 };
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    if (sharing_families.size() > 1) {
        info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        info.queueFamilyIndexCount = static_cast<uint32_t>(sharing_families.size());
        info.pQueueFamilyIndices = sharing_families.data();
    } else {
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult result = fn.vkCreateImage(vk->device, &info, nullptr, &out.image);
    if (result != VK_SUCCESS)
        return fail("vkCreateImage", result);

    VkMemoryRequirements requirements = {};
    fn.vkGetImageMemoryRequirements(vk->device, out.image, &requirements);
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < memory_props.memoryTypeCount; i++) {
        if ((requirements.memoryTypeBits & (1u << i))
            && (memory_props.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            type = i;
            break;
        }
    }
    if (type == UINT32_MAX)
        return fail("no device local memory type");

    VkMemoryAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc_info.allocationSize = requirements.size;
    alloc_info.memoryTypeIndex = type;
    result = fn.vkAllocateMemory(vk->device, &alloc_info, nullptr, &out.memory);
    if (result != VK_SUCCESS)
        return fail("vkAllocateMemory", result);
    result = fn.vkBindImageMemory(vk->device, out.image, out.memory, 0);
    if (result != VK_SUCCESS)
        return fail("vkBindImageMemory", result);

    if (!flow_usage)
        return true;

    VkImageViewCreateInfo view_info = {};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = out.image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    result = fn.vkCreateImageView(vk->device, &view_info, nullptr, &out.view);
    if (result != VK_SUCCESS)
        return fail("vkCreateImageView", result);
    return true;
}

void NvFrameGen::Private::destroyImage(OwnImage &image)
{
    if (image.view)
        fn.vkDestroyImageView(vk->device, image.view, nullptr);
    if (image.image)
        fn.vkDestroyImage(vk->device, image.image, nullptr);
    if (image.memory)
        fn.vkFreeMemory(vk->device, image.memory, nullptr);
    image = {};
}

bool NvFrameGen::Private::createFlowField(FlowField &field)
{
    if (!createImage(field.output, VK_FORMAT_R16G16_S10_5_NV, flow_w, flow_h,
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     VK_OPTICAL_FLOW_USAGE_OUTPUT_BIT_NV))
        return false;
    const VkImageUsageFlags sampled_usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!createImage(field.sampled, VK_FORMAT_R16G16_SNORM, flow_w, flow_h, sampled_usage, 0))
        return false;

    struct pl_vulkan_wrap_params wrap = {};
    wrap.image = field.sampled.image;
    wrap.width = flow_w;
    wrap.height = flow_h;
    wrap.format = VK_FORMAT_R16G16_SNORM;
    wrap.usage = sampled_usage;
    field.tex = pl_vulkan_wrap(gpu, &wrap);
    field.released_to_placebo = false;
    if (!field.tex)
        return fail("pl_vulkan_wrap");
    return true;
}

void NvFrameGen::Private::destroyFlowField(FlowField &field)
{
    pl_tex_destroy(gpu, &field.tex);
    field.released_to_placebo = false;
    destroyImage(field.output);
    destroyImage(field.sampled);
}

pl_tex NvFrameGen::Private::createPlaneTexture(int w, int h, int comps, int depth, bool blit_src)
{
    const auto caps = static_cast<enum pl_fmt_caps>(
        PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_LINEAR | PL_FMT_CAP_RENDERABLE
        | (blit_src ? PL_FMT_CAP_BLITTABLE : 0));
    pl_fmt format = pl_find_fmt(gpu, PL_FMT_UNORM, comps, depth, depth, caps);
    if (!format)
        return nullptr;
    struct pl_tex_params params = {};
    params.w = w;
    params.h = h;
    params.format = format;
    params.sampleable = true;
    params.renderable = true;
    params.blit_src = blit_src;
    return pl_tex_create(gpu, &params);
}

bool NvFrameGen::Private::matchesFormat(const struct pl_frame &frame) const
{
    if (!session || frame.num_planes != num_planes)
        return false;
    for (int i = 0; i < num_planes; i++) {
        pl_tex tex = frame.planes[i].texture;
        if (tex->params.w != plane_w[i] || tex->params.h != plane_h[i]
            || frame.planes[i].components != plane_comps[i])
            return false;
    }
    return true;
}

bool NvFrameGen::Private::configure(const struct pl_frame &frame)
{
    destroyResources();

    num_planes = frame.num_planes;
    for (int i = 0; i < num_planes; i++) {
        plane_w[i] = frame.planes[i].texture->params.w;
        plane_h[i] = frame.planes[i].texture->params.h;
        plane_comps[i] = frame.planes[i].components;
    }
    width = plane_w[0];
    height = plane_h[0];

    if (static_cast<uint32_t>(width) < flow_props.minWidth || static_cast<uint32_t>(width) > flow_props.maxWidth
        || static_cast<uint32_t>(height) < flow_props.minHeight || static_cast<uint32_t>(height) > flow_props.maxHeight) {
        qCWarning(chiakiGui) << "Frame generation: unsupported video size" << width << "x" << height;
        return false;
    }

    // 2x2 vectors by default. 1x1 is finer but much slower; opt in to measure it.
    const int requested_grid = qEnvironmentVariableIntValue("CHIAKI_FRAMEGEN_GRID");
    const struct { int size; VkOpticalFlowGridSizeFlagBitsNV bit; } grids[] = {
        { 1, VK_OPTICAL_FLOW_GRID_SIZE_1X1_BIT_NV },
        { 2, VK_OPTICAL_FLOW_GRID_SIZE_2X2_BIT_NV },
        { 4, VK_OPTICAL_FLOW_GRID_SIZE_4X4_BIT_NV },
    };
    VkOpticalFlowGridSizeFlagBitsNV grid_bit = VK_OPTICAL_FLOW_GRID_SIZE_4X4_BIT_NV;
    grid = 0;
    const int minimum_grid = requested_grid > 0 ? requested_grid : 2;
    for (const auto &candidate : grids) {
        if (candidate.size >= minimum_grid && (flow_props.supportedOutputGridSizes & candidate.bit)) {
            grid = candidate.size;
            grid_bit = candidate.bit;
            break;
        }
    }
    if (!grid) {
        qCWarning(chiakiGui) << "Frame generation: no usable optical flow grid size";
        return false;
    }
    flow_w = (width + grid - 1) / grid;
    flow_h = (height + grid - 1) / grid;

    VkOpticalFlowSessionCreateInfoNV session_info = {};
    session_info.sType = VK_STRUCTURE_TYPE_OPTICAL_FLOW_SESSION_CREATE_INFO_NV;
    session_info.width = width;
    session_info.height = height;
    session_info.imageFormat = VK_FORMAT_R8_UNORM;
    session_info.flowVectorFormat = VK_FORMAT_R16G16_S10_5_NV;
    session_info.outputGridSize = grid_bit;
    // On synthetic pans the slow preset took over 50% longer than medium for no
    // consistent quality gain. It stays available to compare on real content.
    const bool slow_preset = qgetenv("CHIAKI_FRAMEGEN_PRESET") == "slow";
    session_info.performanceLevel = slow_preset
        ? VK_OPTICAL_FLOW_PERFORMANCE_LEVEL_SLOW_NV
        : VK_OPTICAL_FLOW_PERFORMANCE_LEVEL_MEDIUM_NV;
    session_info.flags = VK_OPTICAL_FLOW_SESSION_CREATE_BOTH_DIRECTIONS_BIT_NV;
    VkResult result = fn.vkCreateOpticalFlowSessionNV(vk->device, &session_info, nullptr, &session);
    if (result != VK_SUCCESS)
        return fail("vkCreateOpticalFlowSessionNV", result);

    luma = createPlaneTexture(width, height, 1, 8, true);
    if (!luma)
        return fail("luma texture");
    luma_image = pl_vulkan_unwrap(gpu, luma, nullptr, nullptr);

    for (auto &input : flow_input) {
        if (!createImage(input, VK_FORMAT_R8_UNORM, width, height,
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_OPTICAL_FLOW_USAGE_INPUT_BIT_NV))
            return false;
    }
    if (!createFlowField(fwd) || !createFlowField(bwd))
        return false;

    result = fn.vkBindOpticalFlowSessionImageNV(vk->device, session,
        VK_OPTICAL_FLOW_SESSION_BINDING_POINT_FLOW_VECTOR_NV, fwd.output.view, VK_IMAGE_LAYOUT_GENERAL);
    if (result != VK_SUCCESS)
        return fail("bind forward flow", result);
    result = fn.vkBindOpticalFlowSessionImageNV(vk->device, session,
        VK_OPTICAL_FLOW_SESSION_BINDING_POINT_BACKWARD_FLOW_VECTOR_NV, bwd.output.view, VK_IMAGE_LAYOUT_GENERAL);
    if (result != VK_SUCCESS)
        return fail("bind backward flow", result);

    for (int i = 0; i < num_planes; i++) {
        history[0][i] = createPlaneTexture(plane_w[i], plane_h[i], plane_comps[i], 16, false);
        history[1][i] = createPlaneTexture(plane_w[i], plane_h[i], plane_comps[i], 16, false);
        mid_planes[i] = createPlaneTexture(plane_w[i], plane_h[i], plane_comps[i], 16, false);
        if (!history[0][i] || !history[1][i] || !mid_planes[i])
            return fail("plane texture");
    }

    qCInfo(chiakiGui) << "Frame generation ready:" << width << "x" << height
                      << "flow grid" << grid << "x" << grid << "preset" << (slow_preset ? "slow" : "medium") << "bidirectional";
    return true;
}

bool NvFrameGen::Private::waitIdle()
{
    if (!last_submit_sem)
        return true;
    VkSemaphoreWaitInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    info.semaphoreCount = 1;
    info.pSemaphores = &last_submit_sem;
    info.pValues = &last_submit_value;
    const VkResult result = fn.vkWaitSemaphores(vk->device, &info, kGpuTimeoutNs);
    if (result != VK_SUCCESS)
        return fail("timed out waiting for the GPU", result);
    return true;
}

void NvFrameGen::Private::destroyResources()
{
    if (!session && !luma)
        return;
    // Both libplacebo's and our own work may still reference these. Not
    // vkDeviceWaitIdle: the decoder thread submits to the same device.
    waitIdle();
    pl_gpu_finish(gpu);
    if (session)
        fn.vkDestroyOpticalFlowSessionNV(vk->device, session, nullptr);
    session = VK_NULL_HANDLE;
    pl_tex_destroy(gpu, &luma);
    luma_image = VK_NULL_HANDLE;
    for (auto &input : flow_input)
        destroyImage(input);
    flow_input_initialized = {};
    destroyFlowField(fwd);
    destroyFlowField(bwd);
    flow_images_initialized = false;
    for (int i = 0; i < kMaxPlanes; i++) {
        pl_tex_destroy(gpu, &history[0][i]);
        pl_tex_destroy(gpu, &history[1][i]);
        pl_tex_destroy(gpu, &mid_planes[i]);
    }
    pl_gpu_finish(gpu);
    num_planes = 0;
    have_previous = false;
    last_submit_sem = VK_NULL_HANDLE;
}

void NvFrameGen::Private::barrier(VkCommandBuffer cmd, VkImage image,
                                  VkImageLayout old_layout, VkImageLayout new_layout,
                                  VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                                  VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access)
{
    VkImageMemoryBarrier2 image_barrier = {};
    image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    image_barrier.srcStageMask = src_stage;
    image_barrier.srcAccessMask = src_access;
    image_barrier.dstStageMask = dst_stage;
    image_barrier.dstAccessMask = dst_access;
    image_barrier.oldLayout = old_layout;
    image_barrier.newLayout = new_layout;
    image_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    image_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    image_barrier.image = image;
    image_barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkDependencyInfo dependency = {};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &image_barrier;
    fn.vkCmdPipelineBarrier2(cmd, &dependency);
}

void NvFrameGen::Private::copyImage(VkCommandBuffer cmd, VkImage src, VkImageLayout src_layout,
                                    VkImage dst, int w, int h)
{
    VkImageCopy region = {};
    region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.extent = { static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1 };
    fn.vkCmdCopyImage(cmd, src, src_layout, dst, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
}

bool NvFrameGen::Private::copyPlane(pl_tex src, pl_tex dst, float scale)
{
    pl_shader shader = pl_dispatch_begin(dispatch);

    struct pl_shader_desc desc = {};
    desc.desc.name = "src_tex";
    desc.desc.type = PL_DESC_SAMPLED_TEX;
    desc.binding.object = src;
    desc.binding.address_mode = PL_TEX_ADDRESS_CLAMP;
    desc.binding.sample_mode = PL_TEX_SAMPLE_NEAREST;

    const float out_size[2] = { static_cast<float>(dst->params.w), static_cast<float>(dst->params.h) };
    struct pl_shader_var vars[2] = {};
    vars[0].var = pl_var_vec2("out_size");
    vars[0].data = out_size;
    vars[1].var = pl_var_float("value_scale");
    vars[1].data = &scale;

    struct pl_custom_shader custom = {};
    custom.description = "framegen copy";
    custom.body = kCopyBody;
    custom.input = PL_SHADER_SIG_NONE;
    custom.output = PL_SHADER_SIG_COLOR;
    custom.descriptors = &desc;
    custom.num_descriptors = 1;
    custom.variables = vars;
    custom.num_variables = 2;
    if (!pl_shader_custom(shader, &custom)) {
        pl_dispatch_abort(dispatch, &shader);
        return false;
    }

    struct pl_dispatch_params params = {};
    params.shader = &shader;
    params.target = dst;
    return pl_dispatch_finish(dispatch, &params);
}

// Copy the decoded planes into textures we own, and derive the 8 bit luma image
// the optical flow engine consumes
bool NvFrameGen::Private::storeFrame(const struct pl_frame &frame)
{
    // Hardware decoded frames are only sampleable between acquire and release
    struct pl_frame source = frame;
    if (source.acquire && !source.acquire(gpu, &source))
        return false;
    bool ok = true;
    for (int i = 0; i < num_planes && ok; i++)
        ok = copyPlane(source.planes[i].texture, history[slot][i], 1.0f);
    if (source.release)
        source.release(gpu, &source);
    // The history has 16 bit texels holding the same normalized values as the source
    return ok && copyPlane(history[slot][0], luma, colorValueScale(frame.repr));
}

bool NvFrameGen::Private::estimateMotion(bool run_flow)
{
    // The command buffers and session bindings are free once the last run is done
    if (!waitIdle())
        return false;

    struct pl_vulkan_hold_params hold = {};
    hold.tex = luma;
    hold.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    hold.qf = VK_QUEUE_FAMILY_IGNORED;
    hold.semaphore.sem = luma_held.sem;
    hold.semaphore.value = ++luma_held.value;
    if (!pl_vulkan_hold_ex(gpu, &hold))
        return fail("pl_vulkan_hold_ex(luma)");

    if (run_flow) {
        for (FlowField *field : { &fwd, &bwd }) {
            if (!field->released_to_placebo)
                continue;
            struct pl_vulkan_hold_params flow_hold = {};
            flow_hold.tex = field->tex;
            flow_hold.layout = VK_IMAGE_LAYOUT_GENERAL;
            flow_hold.qf = VK_QUEUE_FAMILY_IGNORED;
            flow_hold.semaphore.sem = field->held.sem;
            flow_hold.semaphore.value = ++field->held.value;
            if (!pl_vulkan_hold_ex(gpu, &flow_hold))
                return fail("pl_vulkan_hold_ex(flow)");
            field->released_to_placebo = false;
        }
    }
    pl_gpu_flush(gpu);

    VkCommandBufferBeginInfo begin = {};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    // 1. On the graphics queue, which libplacebo's images may be used on:
    //    copy the luma into this frame's optical flow input
    VkResult result = fn.vkBeginCommandBuffer(gfx_cmd, &begin);
    if (result != VK_SUCCESS)
        return fail("vkBeginCommandBuffer(copy)", result);
    barrier(gfx_cmd, flow_input[slot].image,
            flow_input_initialized[slot] ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0,
            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    flow_input_initialized[slot] = true;
    copyImage(gfx_cmd, luma_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, flow_input[slot].image, width, height);
    result = fn.vkEndCommandBuffer(gfx_cmd);
    if (result != VK_SUCCESS)
        return fail("vkEndCommandBuffer(copy)", result);

    auto semaphoreInfo = [](VkSemaphore sem, uint64_t value) {
        VkSemaphoreSubmitInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        info.semaphore = sem;
        info.value = value;
        info.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        return info;
    };

    VkSemaphoreSubmitInfo copy_wait = semaphoreInfo(luma_held.sem, luma_held.value);
    VkSemaphoreSubmitInfo copy_signal = semaphoreInfo(copy_done.sem, ++copy_done.value);
    VkCommandBufferSubmitInfo cmd_info = {};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_info.commandBuffer = gfx_cmd;
    VkSubmitInfo2 submit = {};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &copy_wait;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmd_info;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &copy_signal;
    vk->lock_queue(vk, gfx_qf, 0);
    result = fn.vkQueueSubmit2(gfx_queue, 1, &submit, VK_NULL_HANDLE);
    vk->unlock_queue(vk, gfx_qf, 0);
    if (result != VK_SUCCESS)
        return fail("vkQueueSubmit2(copy)", result);
    last_submit_sem = copy_done.sem;
    last_submit_value = copy_done.value;

    struct pl_vulkan_release_params release = {};
    release.tex = luma;
    release.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    release.qf = VK_QUEUE_FAMILY_IGNORED;
    release.semaphore.sem = copy_done.sem;
    release.semaphore.value = copy_done.value;
    pl_vulkan_release_ex(gpu, &release);

    if (!run_flow)
        return true;

    // 2. On the optical flow queue: previous -> current and back
    const int previous = slot ^ 1;
    result = fn.vkBindOpticalFlowSessionImageNV(vk->device, session,
        VK_OPTICAL_FLOW_SESSION_BINDING_POINT_INPUT_NV, flow_input[previous].view, VK_IMAGE_LAYOUT_GENERAL);
    if (result != VK_SUCCESS)
        return fail("bind input", result);
    result = fn.vkBindOpticalFlowSessionImageNV(vk->device, session,
        VK_OPTICAL_FLOW_SESSION_BINDING_POINT_REFERENCE_NV, flow_input[slot].view, VK_IMAGE_LAYOUT_GENERAL);
    if (result != VK_SUCCESS)
        return fail("bind reference", result);

    result = fn.vkBeginCommandBuffer(of_cmd, &begin);
    if (result != VK_SUCCESS)
        return fail("vkBeginCommandBuffer(flow)", result);
    for (FlowField *field : { &fwd, &bwd }) {
        barrier(of_cmd, field->output.image,
                flow_images_initialized ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0,
                VK_PIPELINE_STAGE_2_OPTICAL_FLOW_BIT_NV, VK_ACCESS_2_OPTICAL_FLOW_WRITE_BIT_NV);
        if (!flow_images_initialized) {
            barrier(of_cmd, field->sampled.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        }
    }
    flow_images_initialized = true;

    VkOpticalFlowExecuteInfoNV execute = {};
    execute.sType = VK_STRUCTURE_TYPE_OPTICAL_FLOW_EXECUTE_INFO_NV;
    fn.vkCmdOpticalFlowExecuteNV(of_cmd, session, &execute);

    for (FlowField *field : { &fwd, &bwd }) {
        barrier(of_cmd, field->output.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_2_OPTICAL_FLOW_BIT_NV, VK_ACCESS_2_OPTICAL_FLOW_WRITE_BIT_NV,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        copyImage(of_cmd, field->output.image, VK_IMAGE_LAYOUT_GENERAL, field->sampled.image, flow_w, flow_h);
    }
    result = fn.vkEndCommandBuffer(of_cmd);
    if (result != VK_SUCCESS)
        return fail("vkEndCommandBuffer(flow)", result);

    // Wait for the copy, and for libplacebo to finish sampling the last vectors
    std::array<VkSemaphoreSubmitInfo, 3> waits = {
        semaphoreInfo(copy_done.sem, copy_done.value),
        semaphoreInfo(fwd.held.sem, fwd.held.value),
        semaphoreInfo(bwd.held.sem, bwd.held.value),
    };
    VkSemaphoreSubmitInfo flow_signal = semaphoreInfo(flow_done.sem, ++flow_done.value);
    cmd_info.commandBuffer = of_cmd;
    submit.waitSemaphoreInfoCount = static_cast<uint32_t>(waits.size());
    submit.pWaitSemaphoreInfos = waits.data();
    submit.pSignalSemaphoreInfos = &flow_signal;
    // No lock needed: nothing else submits to the optical flow queue
    result = fn.vkQueueSubmit2(of_queue, 1, &submit, VK_NULL_HANDLE);
    if (result != VK_SUCCESS)
        return fail("vkQueueSubmit2(flow)", result);
    last_submit_sem = flow_done.sem;
    last_submit_value = flow_done.value;

    for (FlowField *field : { &fwd, &bwd }) {
        struct pl_vulkan_release_params flow_release = {};
        flow_release.tex = field->tex;
        flow_release.layout = VK_IMAGE_LAYOUT_GENERAL;
        flow_release.qf = VK_QUEUE_FAMILY_IGNORED;
        flow_release.semaphore.sem = flow_done.sem;
        flow_release.semaphore.value = flow_done.value;
        pl_vulkan_release_ex(gpu, &flow_release);
        field->released_to_placebo = true;
    }
    return true;
}

bool NvFrameGen::Private::interpolate(float value_scale)
{
    for (int i = 0; i < num_planes; i++) {
        pl_shader shader = pl_dispatch_begin(dispatch);

        const pl_tex textures[4] = { history[slot ^ 1][i], history[slot][i], fwd.tex, bwd.tex };
        const char *names[4] = { "prev_tex", "cur_tex", "flow_fwd", "flow_bwd" };
        struct pl_shader_desc descs[4] = {};
        for (int j = 0; j < 4; j++) {
            descs[j].desc.name = names[j];
            descs[j].desc.type = PL_DESC_SAMPLED_TEX;
            descs[j].binding.object = textures[j];
            descs[j].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
            descs[j].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;
        }

        const float out_size[2] = { static_cast<float>(plane_w[i]), static_cast<float>(plane_h[i]) };
        const float luma_texel[2] = { 1.0f / width, 1.0f / height };
        const float uv_to_flow[2] = {
            static_cast<float>(width) / (grid * flow_w),
            static_cast<float>(height) / (grid * flow_h),
        };
        struct pl_shader_var vars[4] = {};
        vars[0].var = pl_var_vec2("out_size");
        vars[0].data = out_size;
        vars[1].var = pl_var_vec2("luma_texel");
        vars[1].data = luma_texel;
        vars[2].var = pl_var_vec2("uv_to_flow");
        vars[2].data = uv_to_flow;
        vars[3].var = pl_var_float("value_scale");
        vars[3].data = &value_scale;

        struct pl_custom_shader custom = {};
        custom.description = "framegen interpolate";
        custom.header = kInterpolateHeader;
        custom.body = kInterpolateBody;
        custom.input = PL_SHADER_SIG_NONE;
        custom.output = PL_SHADER_SIG_COLOR;
        custom.descriptors = descs;
        custom.num_descriptors = 4;
        custom.variables = vars;
        custom.num_variables = 4;
        if (!pl_shader_custom(shader, &custom)) {
            pl_dispatch_abort(dispatch, &shader);
            return fail("interpolation shader");
        }

        struct pl_dispatch_params params = {};
        params.shader = &shader;
        params.target = mid_planes[i];
        if (!pl_dispatch_finish(dispatch, &params))
            return fail("interpolation dispatch");
    }
    return true;
}

std::unique_ptr<NvFrameGen> NvFrameGen::create(pl_log log, pl_vulkan vulkan)
{
    if (!vulkan)
        return nullptr;
    auto d = std::make_unique<Private>();
    d->log = log;
    d->vk = vulkan;
    d->gpu = vulkan->gpu;
    const bool ok = d->init();
    // The destructor cleans up whatever a failed init created
    std::unique_ptr<NvFrameGen> generator(new NvFrameGen(std::move(d)));
    if (!ok)
        return nullptr;
    qCInfo(chiakiGui) << "Frame generation available: NVIDIA optical flow initialized";
    return generator;
}

NvFrameGen::NvFrameGen(std::unique_ptr<Private> d) : d(std::move(d)) {}

NvFrameGen::~NvFrameGen()
{
    // Command pools only exist once the device functions were loaded
    if (!d->of_pool) {
        pl_dispatch_destroy(&d->dispatch);
        return;
    }
    d->destroyResources();
    d->waitIdle();
    pl_gpu_finish(d->gpu);
    for (Semaphore *semaphore : { &d->luma_held, &d->copy_done, &d->flow_done, &d->fwd.held, &d->bwd.held }) {
        if (semaphore->sem)
            pl_vulkan_sem_destroy(d->gpu, &semaphore->sem);
    }
    d->fn.vkDestroyCommandPool(d->vk->device, d->of_pool, nullptr);
    if (d->gfx_pool)
        d->fn.vkDestroyCommandPool(d->vk->device, d->gfx_pool, nullptr);
    pl_dispatch_destroy(&d->dispatch);
}

bool NvFrameGen::process(const struct pl_frame &frame, struct pl_frame *mid)
{
    if (d->failed || !mid)
        return false;
    if (frame.num_planes < 1 || frame.num_planes > kMaxPlanes
        || !pl_color_system_is_ycbcr_like(frame.repr.sys)) {
        // The next usable frame doesn't follow the one we stored
        d->have_previous = false;
        return false;
    }

    // libplacebo requires this once per frame, to garbage collect old passes
    pl_dispatch_reset_frame(d->dispatch);

    const uint64_t begin_us = chiaki_time_now_monotonic_us();
    if (!d->matchesFormat(frame)) {
        const int w = frame.planes[0].texture->params.w;
        const int h = frame.planes[0].texture->params.h;
        if (w == d->rejected_width && h == d->rejected_height)
            return false;
        if (!d->configure(frame)) {
            d->rejected_width = w;
            d->rejected_height = h;
            d->destroyResources();
            return false;
        }
    }

    d->slot ^= 1;
    if (!d->storeFrame(frame)) {
        d->have_previous = false;
        return false;
    }
    const bool interpolatable = d->have_previous;
    if (!d->estimateMotion(interpolatable))
        return false;
    d->have_previous = true;
    if (!interpolatable || !d->interpolate(colorValueScale(frame.repr)))
        return false;

    *mid = frame;
    for (int i = 0; i < d->num_planes; i++)
        mid->planes[i].texture = d->mid_planes[i];
    mid->acquire = nullptr;
    mid->release = nullptr;
    mid->user_data = nullptr;

    const uint64_t now_us = chiaki_time_now_monotonic_us();
    d->stats_frames++;
    d->stats_cpu_us += now_us - begin_us;
    if (!d->stats_start_us) {
        d->stats_start_us = now_us;
    } else if (now_us - d->stats_start_us >= 10000000) {
        qCInfo(chiakiGui) << "Frame generation:" << d->stats_frames << "frames generated in the last"
                          << (now_us - d->stats_start_us) / 1000000.0 << "s, average CPU time (including waits)"
                          << d->stats_cpu_us / 1000.0 / d->stats_frames << "ms";
        d->stats_start_us = now_us;
        d->stats_frames = 0;
        d->stats_cpu_us = 0;
    }
    return true;
}

void NvFrameGen::reset()
{
    d->have_previous = false;
}

bool NvFrameGen::healthy() const
{
    return !d->failed;
}

#endif
