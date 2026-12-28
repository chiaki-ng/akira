#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>

#include "play/volume.hpp"

namespace akira::play {

class AudioOutput {
public:
    enum class Cushion { Direct, Shared };

    virtual ~AudioOutput() = default;

    [[nodiscard]] virtual auto open(unsigned channels, unsigned rate, Cushion cushion) -> std::expected<void, std::string> = 0;
    virtual void play(std::span<const std::int16_t> samples) = 0;
    virtual void close() = 0;
    virtual void setVolume(Volume volume) = 0;
};

}
