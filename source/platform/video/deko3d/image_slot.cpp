#include "platform/video/deko3d/image_slot.hpp"

#include <utility>

namespace akira::platform::deko3d {

ImageSlot::ImageSlot(GpuHost& gpu, int id)
    : m_gpu(&gpu)
    , m_id(id)
{
}

ImageSlot::ImageSlot(ImageSlot&& other) noexcept
    : m_gpu(std::exchange(other.m_gpu, nullptr))
    , m_id(other.m_id)
{
}

ImageSlot& ImageSlot::operator=(ImageSlot&& other) noexcept
{
    std::swap(m_gpu, other.m_gpu);
    std::swap(m_id, other.m_id);
    return *this;
}

ImageSlot::~ImageSlot()
{
    if (m_gpu)
        m_gpu->freeImageSlot(m_id);
}

auto ImageSlot::claim(GpuHost& gpu) -> std::optional<ImageSlot>
{
    const std::optional<int> id = gpu.allocateImageSlot();
    if (!id)
        return std::nullopt;
    return ImageSlot{ gpu, *id };
}

}
