#pragma once

#include <optional>

#include "platform/video/deko3d/gpu_host.hpp"

namespace akira::platform::deko3d {

class ImageSlot {
public:
    [[nodiscard]] static auto claim(GpuHost& gpu) -> std::optional<ImageSlot>;

    ImageSlot(ImageSlot&& other) noexcept;
    ImageSlot& operator=(ImageSlot&& other) noexcept;
    ImageSlot(const ImageSlot&) = delete;
    ImageSlot& operator=(const ImageSlot&) = delete;
    ~ImageSlot();

    auto id() const -> int { return m_id; }

private:
    ImageSlot(GpuHost& gpu, int id);

    GpuHost* m_gpu;
    int m_id;
};

}
