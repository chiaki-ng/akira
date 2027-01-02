#include "platform/display/fixed/provider.hpp"

namespace akira::platform::fixed
{

auto FixedDisplayProvider::awaitRefresh() -> Clock::time_point
{
    if (!m_vsync)
        m_vsync.emplace();
    return m_vsync->await(m_clock);
}

}
