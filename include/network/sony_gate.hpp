#pragma once

#include <atomic>
#include <string_view>

namespace akira::network {

class SonyGate {
public:
    class Pass {
    public:
        Pass();
        ~Pass();
        Pass(const Pass&) = delete;
        Pass& operator=(const Pass&) = delete;
    };

    static void close(bool closed);
    static bool isClosed();
    static bool refuses(std::string_view host);
    static bool refusesUrl(std::string_view url);

private:
    static std::string_view hostOf(std::string_view url);

    static bool isSony(std::string_view host);

    static inline std::atomic<bool> closed_{false};
    static inline std::atomic<int> passes_{0};
    static inline thread_local int threadPasses_ = 0;
};

}
