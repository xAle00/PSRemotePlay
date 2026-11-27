// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#pragma once

#include <QtGlobal>

#include <memory>

extern "C" {
#include <libplacebo/renderer.h>
#include <libplacebo/vulkan.h>
}

#include <vulkan/vulkan.h>

#if defined(VK_NV_optical_flow)
#define CHIAKI_ENABLE_NV_FRAMEGEN 1
#else
#define CHIAKI_ENABLE_NV_FRAMEGEN 0
#endif

/**
 * 2x frame generation for the Vulkan renderer, using the NVIDIA optical flow
 * accelerator (VK_NV_optical_flow) for bidirectional motion vectors.
 *
 * Interpolation happens on the decoded YUV planes at source resolution, so
 * colour management, HDR metadata and luma upscaling hooks apply to generated
 * frames exactly as they do to decoded ones.
 *
 * All methods must be called from the render thread.
 */
class NvFrameGen
{
public:
    /** Returns nullptr (and logs why) if the device can't run frame generation. */
    static std::unique_ptr<NvFrameGen> create(pl_log log, pl_vulkan vulkan);

    ~NvFrameGen();

    NvFrameGen(const NvFrameGen &) = delete;
    NvFrameGen &operator=(const NvFrameGen &) = delete;

    /**
     * Feed the next decoded frame. If there is a compatible previous frame, writes
     * the frame halfway between the two to `mid` and returns true.
     *
     * `mid` borrows textures owned by this object: it stays valid until the next
     * call to process() or until destruction, and must not be unmapped.
     */
    bool process(const struct pl_frame &frame, struct pl_frame *mid);

    /** Forget the previous frame, e.g. after a stream restart or a skipped period. */
    void reset();

    /** False after an unrecoverable Vulkan error. */
    bool healthy() const;

private:
    struct Private;
    explicit NvFrameGen(std::unique_ptr<Private> d);
    std::unique_ptr<Private> d;
};
