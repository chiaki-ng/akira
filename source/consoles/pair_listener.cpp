#include "network/nifm_session.hpp"
#include "consoles/pair_listener.hpp"

#include "play/chiaki_core.hpp"
#include "consoles/pair_crypto.hpp"
#include "network/socket.hpp"
#include "util/json_document.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <format>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <switch.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>

#include <json-c/json.h>

namespace akira::consoles {

namespace {


bool sendExact(int fd, const uint8_t* buf, std::size_t n) {
    std::size_t sent = 0;
    while (sent < n) {
        ssize_t s = send(fd, buf + sent, n - sent, 0);
        if (s <= 0)
            return false;
        sent += static_cast<std::size_t>(s);
    }
    return true;
}

std::string jsonStr(json_object* obj, const char* key) {
    json_object* v = nullptr;
    if (json_object_object_get_ex(obj, key, &v) && v)
        return json_object_get_string(v);
    return "";
}

std::optional<PairedCredentials> parsePayload(const libchiaking::SecretBytes& plaintext) {
    const std::optional<json::Document> document =
        json::Document::parse(std::string_view(reinterpret_cast<const char*>(plaintext.data()), plaintext.size()));
    if (!document)
        return std::nullopt;
    json_object* root = document->root();

    PairedCredentials out;
    out.duid = jsonStr(root, "duid");
    out.account = libchiaking::AccountId::from_base64(jsonStr(root, "account_id"));
    out.onlineId = jsonStr(root, "online_id");
    json_object* npsso = nullptr;
    if (json_object_object_get_ex(root, "npsso", &npsso) && npsso && json_object_get_string_len(npsso) > 0)
        out.npsso.emplace(libchiaking::SecretString{std::string_view(json_object_get_string(npsso),
            static_cast<std::size_t>(json_object_get_string_len(npsso)))});
    if (!out.npsso && out.duid.empty())
        return std::nullopt;
    return out;
}

}  // namespace

PairListener::~PairListener() {
    stop();
}

PairListener::PairListener(play::ChiakiCore& core)
    : core_(core) {
}

std::optional<libchiaking::AccessCode> PairListener::generateCode() {
    constexpr std::uint32_t codes = 10000;
    constexpr std::uint32_t fair = std::numeric_limits<std::uint32_t>::max() - std::numeric_limits<std::uint32_t>::max() % codes;
    while (true) {
        std::array<std::byte, 4> raw{};
        if (!core_.random().fill_bytes(raw))
            return std::nullopt;
        const auto value = std::bit_cast<std::uint32_t>(raw);
        if (value < fair)
            return libchiaking::AccessCode::parse(std::format("{:04}", value % codes));
    }
}

std::string PairListener::localIpv4() {
    const auto nifm = network::NifmSession::open();
    const auto config = nifm ? nifm->ipConfig() : std::unexpected(nifm.error());
    if (!config || config->address.is_unspecified())
        return "";
    return libchiaking::platform::to_string(config->address);
}

void PairListener::start(int port, libchiaking::AccessCode code, EventCallback onEvent, ImportCallback onImport) {
    stop();
    onEvent_ = std::move(onEvent);
    onImport_ = std::move(onImport);
    auto started = libchiaking::platform::Thread::start(core_.threading(), "pair-listener",
        libchiaking::platform::ThreadRole::unspecified,
        [this, port, code = std::move(code)](libchiaking::platform::StopToken stop) { run(port, code, stop); });
    if (!started) {
        if (onEvent_) onEvent_(ListenerEvent::Error);
        return;
    }
    thread_ = std::move(started).value();
}

void PairListener::stop() {
    static_cast<void>(thread_.request_stop());
    thread_ = libchiaking::platform::Thread{};
}

bool PairListener::receive(int fd, std::span<std::byte> into, const libchiaking::platform::StopToken& stop,
                           std::chrono::steady_clock::time_point deadline) {
    std::size_t got = 0;
    while (got < into.size()) {
        if (stop.stop_requested())
            return false;
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (left <= std::chrono::milliseconds::zero())
            return false;
        struct pollfd pfd = {};
        pfd.fd = fd;
        pfd.events = POLLIN;
        const int ready = poll(&pfd, 1, static_cast<int>(std::min(left, kReceiveSlice).count()));
        if (ready < 0)
            return false;
        if (ready == 0)
            continue;
        const ssize_t r = recv(fd, into.data() + got, into.size() - got, 0);
        if (r <= 0)
            return false;
        got += static_cast<std::size_t>(r);
    }
    return true;
}

void PairListener::run(int port, const libchiaking::AccessCode& code, const libchiaking::platform::StopToken& stop) {
    const auto listening = network::Socket::open(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (!listening) {
        if (onEvent_) onEvent_(ListenerEvent::Error);
        return;
    }
    const int listenSock = listening->descriptor();

    int one = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (bind(listenSock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
        if (onEvent_) onEvent_(ListenerEvent::Error);
        return;
    }
    if (listen(listenSock, 1) < 0) {
        if (onEvent_) onEvent_(ListenerEvent::Error);
        return;
    }

    int listenFlags = fcntl(listenSock, F_GETFL, 0);
    fcntl(listenSock, F_SETFL, listenFlags | O_NONBLOCK);

    if (onEvent_) onEvent_(ListenerEvent::Listening);

    KeyExchange exchange{core_.crypto(), core_.random()};
    auto startTime = std::chrono::steady_clock::now();
    int tries = 0;

    while (!stop.stop_requested()) {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::steady_clock::now() - startTime)
                           .count();
        if (elapsed >= kWindowSeconds) {
            if (onEvent_) onEvent_(ListenerEvent::TimedOut);
            break;
        }

        struct pollfd pfd = {};
        pfd.fd = listenSock;
        pfd.events = POLLIN;
        int pr = poll(&pfd, 1, 500);
        if (pr <= 0 || !(pfd.revents & POLLIN))
            continue;

        struct sockaddr_in clientAddr = {};
        socklen_t clientLen = sizeof(clientAddr);
        const std::optional<network::Socket> accepted =
            network::Socket::adopt(accept(listenSock, reinterpret_cast<struct sockaddr*>(&clientAddr), &clientLen));
        if (!accepted)
            continue;
        const int clientSock = accepted->descriptor();
        int clientFlags = fcntl(clientSock, F_GETFL, 0);
        fcntl(clientSock, F_SETFL, clientFlags & ~O_NONBLOCK);
        struct timeval ctv = {5, 0};
        setsockopt(clientSock, SOL_SOCKET, SO_RCVTIMEO, &ctv, sizeof(ctv));

        if (onEvent_) onEvent_(ListenerEvent::ClientConnected);
        const auto clientDeadline = std::chrono::steady_clock::now() + kClientWindow;

        std::optional<KeyExchange::Offer> offered = exchange.offer();
        if (!offered) {
            if (onEvent_) onEvent_(ListenerEvent::Error);
            continue;
        }

        const std::vector<std::byte> helloBytes = offered->hello.encode();
        if (!sendExact(clientSock, reinterpret_cast<const uint8_t*>(helloBytes.data()), helloBytes.size())) {
            if (onEvent_) onEvent_(ListenerEvent::Error);
            continue;
        }

        std::vector<std::byte> buf(KeyExchange::sealedHeaderSize);
        if (!receive(clientSock, buf, stop, clientDeadline)) {
            if (onEvent_) onEvent_(ListenerEvent::Error);
            continue;
        }

        const std::size_t ctLen =
            KeyExchange::ciphertextSize(std::span(buf).first<KeyExchange::sealedHeaderSize>());
        if (ctLen > KeyExchange::largestCiphertext) {
            if (onEvent_) onEvent_(ListenerEvent::Error);
            continue;
        }

        buf.resize(KeyExchange::sealedHeaderSize + ctLen + KeyExchange::macSize);
        if (!receive(clientSock, std::span(buf).subspan(KeyExchange::sealedHeaderSize), stop, clientDeadline)) {
            if (onEvent_) onEvent_(ListenerEvent::Error);
            continue;
        }

        const auto opened = exchange.open(offered->hello, *offered->key, buf, code);
        std::optional<PairedCredentials> creds;
        if (opened)
            creds = parsePayload(*opened);

        bool imported = creds.has_value();

        uint8_t ack = 0x02;
        if (imported)
            ack = 0x01;
        else if (!opened && opened.error() == KeyExchange::OpenFailure::badMac)
            ack = 0x00;
        sendExact(clientSock, &ack, 1);

        if (imported) {
            if (onImport_) onImport_(std::move(*creds));
            if (onEvent_) onEvent_(ListenerEvent::Imported);
            break;
        }

        if (!opened && opened.error() == KeyExchange::OpenFailure::badMac) {
            tries++;
            if (tries >= kMaxTries) {
                if (onEvent_) onEvent_(ListenerEvent::LockedOut);
                break;
            }
            if (onEvent_) onEvent_(ListenerEvent::BadCode);
            continue;
        }

        if (onEvent_) onEvent_(ListenerEvent::Error);
        continue;
    }
}

}
