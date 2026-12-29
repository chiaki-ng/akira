#include "platform/video/deko3d/block_match_provider.hpp"

#include <algorithm>

#include "platform/video/deko3d/block_match_generator.hpp"

namespace akira::platform::deko3d {

BlockMatchProvider::BlockMatchProvider(std::uint32_t motionHeight, std::uint32_t mostBetween)
    : m_motion_height(motionHeight)
    , m_most_between(mostBetween)
{
}

auto BlockMatchProvider::create(GpuHost& gpu, ShaderSource& shaders, Size picture) const
    -> std::expected<std::unique_ptr<FrameGenerator>, Failure>
{
    const std::uint32_t shrink
        = std::clamp((picture.height + m_motion_height - 1) / m_motion_height, leastShrunk, mostShrunk);
    return BlockMatchGenerator::create(gpu, shaders, picture, shrink, m_most_between);
}

}
