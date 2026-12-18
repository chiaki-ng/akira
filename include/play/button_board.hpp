#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "play/remap_target.hpp"

namespace akira::play {

class ControllerSettings;

class ButtonBoard {
public:
    enum class Side { Leading, Trailing, Touchpad };

    struct Target {
        RemapTarget key;
        std::string_view name;
        std::string_view image;
        Side side = Side::Leading;
    };

    explicit ButtonBoard(ControllerSettings& settings);

    static auto targets() -> const std::vector<Target>&;
    static auto label(std::uint64_t button) -> std::string_view;
    static auto image(std::uint64_t button) -> std::string_view;

    auto mapping(RemapTarget key) const -> std::vector<std::uint64_t>;
    auto isDefault(RemapTarget key) const -> bool;
    auto conflicts(RemapTarget key) const -> bool;

    void assign(RemapTarget key, std::vector<std::uint64_t> combo);
    void reset(RemapTarget key);
    void resetAll();

private:
    static auto sorted(std::vector<std::uint64_t> buttons) -> std::vector<std::uint64_t>;

    ControllerSettings* settings;
};

}
