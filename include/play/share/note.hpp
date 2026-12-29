#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include <libchiaking/play_types.hpp>

namespace akira::play::share {

class Note {
public:
    static constexpr std::size_t longestText = 1024;
    static constexpr std::size_t codeSize = 4;

    static auto farewell() -> Note;
    static auto decode(std::span<const std::byte> data) -> std::optional<Note>;
    auto encode() const -> libchiaking::SecretBytes;
    auto clone() const -> Note;

    auto text() const -> std::string_view { return exchange.view(); }
    auto isFarewell() const -> bool { return leaving; }
    auto code() const -> std::string_view { return digits.view(); }

    [[nodiscard]] auto write(std::string_view text) -> bool;
    [[nodiscard]] auto writeCode(std::string_view code) -> bool;

private:
    static constexpr std::byte farewellMark{ 0xff };

    libchiaking::SecretString exchange;
    libchiaking::SecretString digits;
    bool leaving = false;
};

}
