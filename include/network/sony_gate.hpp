#pragma once

#include <atomic>
#include <string_view>

namespace akira::network {

class SonyGate {
public:
    static void close(bool closed);
    static bool isClosed();
    static bool refuses(std::string_view host);
    static bool refusesUrl(std::string_view url);

private:
    static std::string_view hostOf(std::string_view url);

    static inline std::atomic<bool> closed_{false};
};

}
