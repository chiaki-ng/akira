#pragma once

#include <array>
#include <chrono>
#include <ctime>
#include <format>
#include <optional>
#include <string>

namespace akira::time {

inline auto local(std::time_t when) -> std::optional<std::tm>
{
    std::tm broken{};
    if (!localtime_r(&when, &broken))
        return std::nullopt;
    return broken;
}

inline auto local(std::chrono::system_clock::time_point when) -> std::optional<std::tm>
{
    return local(std::chrono::system_clock::to_time_t(when));
}

inline auto clockText(std::chrono::system_clock::time_point when) -> std::string
{
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(when.time_since_epoch()).count() % 1000;
    const std::tm broken = local(when).value_or(std::tm{});
    return std::format("{:02}:{:02}:{:02}.{:03}", broken.tm_hour, broken.tm_min, broken.tm_sec, static_cast<int>(ms));
}

inline auto formatted(std::time_t when, const char* pattern) -> std::string
{
    const std::optional<std::tm> broken = local(when);
    std::array<char, 64> text{};
    if (!broken || std::strftime(text.data(), text.size(), pattern, &*broken) == 0)
        return {};
    return text.data();
}

}
