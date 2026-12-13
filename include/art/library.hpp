#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "art/kind.hpp"
#include "art/source.hpp"
#include "art/store.hpp"

class HttpPool;
class HttpSession;

namespace akira::app {
class UiDispatcher;
}

namespace akira::art {

class Library final : public Source {
public:
    Library(HttpPool& http, app::UiDispatcher& dispatcher);

    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;

    void fetch(const Address& address, Delivery done) override;
    void clear(Kind kind);

private:
    static constexpr long timeoutSeconds = 20;

    struct Waiting {
        Kind kind;
        std::vector<Delivery> deliveries;
    };

    void download(HttpSession& session, const std::string& url, Kind kind);
    auto downloaded(HttpSession& session, const std::string& url, Kind kind) -> std::optional<Bytes>;
    void deliver(const std::string& url, std::optional<Bytes> bytes);

    HttpPool& http;
    app::UiDispatcher& dispatcher;
    Store store;
    std::mutex mutex;
    std::map<std::string, Waiting, std::less<>> waiting;
};

}
