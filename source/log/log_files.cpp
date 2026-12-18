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

    time_t now = time(nullptr);
    struct tm* t = localtime(&now);
    return akira::text::format("{}/{:02}{:02}{:02}_{:02}{:02}{:02}.log",
             directory, t->tm_mday, t->tm_mon + 1, t->tm_year % 100,
             t->tm_hour, t->tm_min, t->tm_sec);
}

std::string LogFiles::connectionLogPath(const std::string& connType)
{
    mkdir(directory, 0755);

    pruneOldLogs();

    time_t now = time(nullptr);
    struct tm* t = localtime(&now);
    return akira::text::format("{}/{:02}{:02}{:02}_{:02}{:02}{:02}_{}.log",
             directory, t->tm_mday, t->tm_mon + 1, t->tm_year % 100,
             t->tm_hour, t->tm_min, t->tm_sec, connType);
}

}
