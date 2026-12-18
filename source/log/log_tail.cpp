#include "log/log_tail.hpp"

#include <chrono>
#include <ctime>
#include <format>

#include "util/text_format.hpp"
#include "util/local_time.hpp"

namespace akira::log {

LogTail::LogTail(std::size_t capacity, Stamp stamp)
    : capacity(capacity)
    , stamp(stamp)
{
}

void LogTail::mask(std::string needle, std::string replacement)
{
    std::lock_guard<std::mutex> lock(mutex);
    masks.emplace_back(std::move(needle), std::move(replacement));
}

void LogTail::push(std::string_view line)
{
    std::lock_guard<std::mutex> lock(mutex);
    std::string safeLine(line);
    for (const auto& [needle, replacement] : masks)
        replaceAll(safeLine, needle, replacement);
    kept.push_back(stamp == Stamp::Clock ? akira::time::clockText(std::chrono::system_clock::now()) + " " + safeLine : std::move(safeLine));
    while (kept.size() > capacity)
        kept.pop_front();
}

std::vector<std::string> LogTail::lines() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return {kept.begin(), kept.end()};
}

void LogTail::replaceAll(std::string& text, const std::string& needle, const std::string& replacement)
{
    if (needle.empty() || needle == replacement)
        return;
    size_t position = 0;
    while ((position = text.find(needle, position)) != std::string::npos)
    {
        text.replace(position, needle.size(), replacement);
        position += replacement.size();
    }
}


}
