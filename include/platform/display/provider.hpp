#pragma once

#include <cstdint>
#include <optional>

#include "play/refresh_source.hpp"

namespace akira::platform
{

class DisplayProvider : public play::RefreshSource
{
public:
    virtual void prepare() = 0;
    virtual void streaming(bool active) = 0;
    virtual void swapIntervalChanged() = 0;
    [[nodiscard]] virtual auto screenRate() -> std::optional<std::uint32_t> = 0;
};

}
