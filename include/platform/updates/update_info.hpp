#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

namespace akira::platform
{

struct UpdateInfo {
    std::string version;
    std::string tag;
    std::string channel;
    std::string nroUrl;
    std::string sha256Url;
    std::string sha256;
    std::string notesUrl;
    std::string notes;
    int64_t size = 0;
};

using UpdateCheckResult = std::expected<std::optional<UpdateInfo>, std::string>;

}
