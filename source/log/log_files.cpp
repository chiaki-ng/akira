#include "log/log_files.hpp"

#include <algorithm>
#include <ranges>
#include <ctime>
#include <filesystem>
#include <format>
#include <sys/stat.h>
#include <utility>
#include <vector>

#include "util/text_format.hpp"
#include "util/local_time.hpp"

namespace akira::log {

void LogFiles::pruneOldLogs()
{
    static constexpr size_t KEEP = 40;

    std::error_code failed;
    std::filesystem::directory_iterator listing(directory, failed);
    if (failed)
        return;

    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> logFiles;
    for (const auto& entry : listing) {
        if (entry.path().extension() != ".log" || entry.path().stem().empty())
            continue;
        std::error_code unread;
        const auto written = entry.last_write_time(unread);
        logFiles.emplace_back(unread ? std::filesystem::file_time_type::min() : written, entry.path());
    }

    if (logFiles.size() < KEEP)
        return;

    std::ranges::sort(logFiles);
    const size_t toDelete = logFiles.size() - (KEEP - 1);
    for (const auto& [written, path] : logFiles | std::views::take(toDelete)) {
        std::error_code kept;
        std::filesystem::remove(path, kept);
    }
}

std::string LogFiles::appLogPath()
{
    mkdir(directory, 0755);

    pruneOldLogs();

    return akira::text::format("{}/{}.log", directory, akira::time::formatted(std::time(nullptr), "%d%m%y_%H%M%S"));
}

std::string LogFiles::connectionLogPath(const std::string& connType)
{
    mkdir(directory, 0755);

    pruneOldLogs();

    return akira::text::format("{}/{}_{}.log", directory, akira::time::formatted(std::time(nullptr), "%d%m%y_%H%M%S"), connType);
}

}
