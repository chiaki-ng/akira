#ifndef AKIRA_BOOT_TRACE_HPP
#define AKIRA_BOOT_TRACE_HPP

#include <switch.h>

#include <array>
#include <string_view>

namespace akira::app {

class BootTrace {
public:
    static void install(const char* appName, const char* version, const char* directory);
    static void stage(const char* name);

private:
    static void createDirectories(std::string_view directory);
    static void write(const char* path, std::string_view text, bool append);

    static inline std::array<char, FS_MAX_PATH> s_bootPath{};
};

}

#endif
