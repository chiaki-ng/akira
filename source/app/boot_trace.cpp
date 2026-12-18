#include "app/boot_trace.hpp"

#include "log/log.hpp"

#include <algorithm>
#include <format>
#include <string_view>

namespace akira::app {

void BootTrace::install(const char* appName, const char* version, const char* directory)
{
    createDirectories(directory);
    s_bootPath.fill('\0');
    std::format_to_n(s_bootPath.data(), s_bootPath.size() - 1, "{}/{}-boot.txt", directory, appName);
    std::array<char, 160> line{};
    const auto out = std::format_to_n(line.data(), line.size() - 1, "{} {} boot trace\n", appName, version);
    write(s_bootPath.data(), {line.data(), static_cast<std::size_t>(out.size)}, false);
    u64 debugger = 0;
    const Result debuggerQuery = svcGetInfo(&debugger, InfoType_DebuggerAttached, INVALID_HANDLE, 0);
    const auto probe = std::format_to_n(line.data(), line.size() - 1, "debugger-attached query 0x{:x} value {}\n", debuggerQuery, debugger);
    write(s_bootPath.data(), {line.data(), std::min<std::size_t>(static_cast<std::size_t>(probe.size), line.size() - 1)}, true);
    stage("install");
}

void BootTrace::stage(const char* name)
{
    log::Log::process().flush();
    if (!s_bootPath[0])
        return;
    std::array<char, 128> line{};
    const auto out = std::format_to_n(line.data(), line.size() - 1, "{} {}\n", armGetSystemTick(), name);
    write(s_bootPath.data(), {line.data(), std::min<std::size_t>(static_cast<std::size_t>(out.size), line.size() - 1)}, true);
}

void BootTrace::createDirectories(std::string_view directory)
{
    FsFileSystem* sdmc = fsdevGetDeviceFileSystem("sdmc");
    if (!sdmc)
        return;
    std::array<char, FS_MAX_PATH> path{};
    for (std::size_t end = directory.find('/', 1); ; end = directory.find('/', end + 1)) {
        const std::string_view prefix = directory.substr(0, end);
        path.fill('\0');
        std::ranges::copy(prefix.substr(0, path.size() - 1), path.begin());
        fsFsCreateDirectory(sdmc, path.data());
        if (end == std::string_view::npos)
            break;
    }
}

void BootTrace::write(const char* path, std::string_view text, bool append)
{
    FsFileSystem* sdmc = fsdevGetDeviceFileSystem("sdmc");
    if (!sdmc)
        return;
    if (!append)
        fsFsDeleteFile(sdmc, path);
    fsFsCreateFile(sdmc, path, 0, 0);
    FsFile file{};
    if (R_FAILED(fsFsOpenFile(sdmc, path, FsOpenMode_Write | FsOpenMode_Append, &file)))
        return;
    s64 size = 0;
    if (append)
        fsFileGetSize(&file, &size);
    fsFileWrite(&file, size, text.data(), text.size(), FsWriteOption_Flush);
    fsFileClose(&file);
}

}
