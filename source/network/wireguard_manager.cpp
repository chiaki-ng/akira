#include "network/wireguard_manager.hpp"
#include "settings/developer_settings.hpp"
#include "play/chiaki_core.hpp"
#include "network/tunnel_stack.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <ranges>
#include <span>
#include <sstream>
#include <string_view>
#include <cstring>
#include <charconv>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "log/log.hpp"
#include "util/text_format.hpp"
#include "util/text_trim.hpp"

namespace akira::network {

void WireGuardManager::forwardLibraryLog(const char* message) {
    const settings::DeveloperSettings* developer = libraryLogSettings.load(std::memory_order_acquire);
    if (developer && developer->wireguardLog())
        log::info("WG-LIB: {}", message);
}

void WireGuardManager::placeLibraryThread(WgThreadName name, void*) {
    if (name == WG_THREAD_NAME_RECV)
        play::ChiakiCore::placeCurrentThread(libchiaking::platform::ThreadRole::transport);
}

WireGuardManager::WireGuardManager(const settings::DeveloperSettings& developer, play::ChiakiCore& core)
    : core(core) {
    memset(&config, 0, sizeof(config));
    libraryLogSettings.store(&developer, std::memory_order_release);
    wg_set_log_callback(forwardLibraryLog);
    wg_thread_set_affinity_cb(placeLibraryThread, nullptr);
}

WireGuardManager::~WireGuardManager() {
    disconnect();
    wg_thread_set_affinity_cb(nullptr, nullptr);
    libchiaking::memory::secure_zero(std::span(&config, 1));
    libraryLogSettings.store(nullptr, std::memory_order_release);
}

bool WireGuardManager::configExists() const {
    std::ifstream file(CONFIG_PATH);
    return file.good();
}

std::optional<uint16_t> WireGuardManager::uint16Of(std::string_view text) {
    uint16_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        return std::nullopt;
    return value;
}

auto WireGuardManager::valueOf(std::string_view line) -> std::string_view {
    const size_t pos = line.find('=');
    if (pos == std::string_view::npos)
        return {};
    return akira::text::trimmed(line.substr(pos + 1));
}

auto WireGuardManager::readSecret(const std::string& path) -> std::optional<libchiaking::SecretString> {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open())
        return std::nullopt;
    const std::streamoff size = file.tellg();
    if (size < 0)
        return std::nullopt;
    file.seekg(0);
    libchiaking::SecretString text;
    text.resize(static_cast<std::size_t>(size));
    if (!file.read(text.data(), size))
        return std::nullopt;
    return text;
}

auto WireGuardManager::terminated(std::string_view value) -> libchiaking::SecretString {
    libchiaking::SecretString text{value};
    text += '\0';
    return text;
}

bool WireGuardManager::parseConfigFile(const std::string& path, WgConfig& cfg) {
    log::info("WG: parseConfigFile({})", path);
    const std::optional<libchiaking::SecretString> text = readSecret(path);
    if (!text) {
        lastError = "Cannot open config file";
        log::error("WG: cannot open config file");
        return false;
    }
    log::info("WG: config file opened");

    std::string section;
    libchiaking::SecretString privateKey;
    libchiaking::SecretString presharedKey;
    std::string publicKey, endpoint, address;
    uint16_t port = 51820;
    uint16_t keepalive = 25;
    uint16_t mtu = WG_DEFAULT_MTU;
    std::vector<RoutingNetworkProvider::Prefix> allowed;

    for (const auto piece : std::views::split(text->view(), '\n')) {
        const std::string_view line(piece.begin(), piece.end());
        if (line.empty() || line[0] == '#')
            continue;

        if (line[0] == '[') {
            size_t end = line.find(']');
            if (end != std::string_view::npos)
                section = line.substr(1, end - 1);
            continue;
        }

        const std::string_view key = akira::text::trimmed(line.substr(0, line.find('=')));
        if (section == "Interface" && key == "MTU") {
            const std::string_view value = valueOf(line);
            int parsed = 0;
            auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (error != std::errc{} || end != value.data() + value.size() ||
                parsed < WG_MIN_MTU || parsed > WG_MAX_MTU) {
                lastError = akira::text::format("Invalid MTU: expected {}-{}", WG_MIN_MTU, WG_MAX_MTU);
                log::error("WG: {}", lastError);
                return false;
            }
            mtu = static_cast<uint16_t>(parsed);
            log::info("WG: configured MTU: {}", mtu);
        } else if (section == "Peer" && key == "AllowedIPs") {
            std::stringstream list{std::string(valueOf(line))};
            std::string entry;
            while (std::getline(list, entry, ',')) {
                const std::string_view trimmed = akira::text::trimmed(entry);
                if (trimmed.empty())
                    continue;
                if (auto prefix = RoutingNetworkProvider::Prefix::parse(trimmed))
                    allowed.push_back(*prefix);
                else
                    log::info("WG: AllowedIPs entry {} is not routed through the tunnel", trimmed);
            }
        } else if (line.find("PrivateKey") != std::string_view::npos) {
            privateKey = libchiaking::SecretString{valueOf(line)};
            log::info("WG: found PrivateKey");
        } else if (line.find("PublicKey") != std::string_view::npos) {
            publicKey = valueOf(line);
            log::info("WG: found PublicKey");
        } else if (line.find("Endpoint") != std::string_view::npos) {
            std::string ep(valueOf(line));
            log::info("WG: found Endpoint: {}", ep);
            size_t colonPos = ep.rfind(':');
            if (colonPos != std::string::npos) {
                endpoint = ep.substr(0, colonPos);
                const std::string portStr = ep.substr(colonPos + 1);
                log::info("WG: parsing port: {}", portStr);
                const std::optional<uint16_t> parsed = uint16Of(portStr);
                if (!parsed || *parsed == 0) {
                    lastError = akira::text::format("Invalid Endpoint port: {}", portStr);
                    log::error("WG: {}", lastError);
                    return false;
                }
                port = *parsed;
            } else {
                endpoint = ep;
            }
            log::info("WG: endpoint={} port={}", endpoint, port);
        } else if (line.find("Address") != std::string_view::npos) {
            address = valueOf(line);
            log::info("WG: found Address: {}", address);
            size_t slashPos = address.find('/');
            if (slashPos != std::string::npos)
                address = address.substr(0, slashPos);
            size_t commaPos = address.find(',');
            if (commaPos != std::string::npos)
                address = address.substr(0, commaPos);
            log::info("WG: parsed address: {}", address);
        } else if (line.find("PresharedKey") != std::string_view::npos) {
            presharedKey = libchiaking::SecretString{valueOf(line)};
            log::info("WG: found PresharedKey");
        } else if (line.find("PersistentKeepalive") != std::string_view::npos) {
            const std::string_view kaStr = valueOf(line);
            log::info("WG: found PersistentKeepalive: {}", kaStr);
            const std::optional<uint16_t> parsed = uint16Of(kaStr);
            if (!parsed) {
                lastError = akira::text::format("Invalid PersistentKeepalive: {}", kaStr);
                log::error("WG: {}", lastError);
                return false;
            }
            keepalive = *parsed;
        }
    }

    log::info("WG: validating parsed values");
    if (privateKey.empty()) {
        lastError = "Missing PrivateKey";
        log::error("WG: {}", lastError);
        return false;
    }
    if (publicKey.empty()) {
        lastError = "Missing PublicKey";
        log::error("WG: {}", lastError);
        return false;
    }
    if (endpoint.empty()) {
        lastError = "Missing Endpoint";
        log::error("WG: {}", lastError);
        return false;
    }
    if (address.empty()) {
        lastError = "Missing Address";
        log::error("WG: {}", lastError);
        return false;
    }

    log::info("WG: decoding private key");
    if (wg_key_from_base64(cfg.private_key, terminated(privateKey.view()).data()) != 0) {
        lastError = "Invalid PrivateKey format";
        log::error("WG: {}", lastError);
        return false;
    }
    log::info("WG: decoding public key");
    if (wg_key_from_base64(cfg.peer_public_key, publicKey.c_str()) != 0) {
        lastError = "Invalid PublicKey format";
        log::error("WG: {}", lastError);
        return false;
    }

    log::info("WG: parsing tunnel IP: {}", address);
    if (inet_pton(AF_INET, address.c_str(), &cfg.tunnel_ip) != 1) {
        lastError = "Invalid Address format";
        log::error("WG: {}", lastError);
        return false;
    }

    log::info("WG: setting endpoint host: {}", endpoint);
    strncpy(cfg.endpoint_host, endpoint.c_str(), sizeof(cfg.endpoint_host) - 1);
    cfg.endpoint_port = port;
    cfg.keepalive_interval = keepalive;
    cfg.mtu = mtu;
    if (!presharedKey.empty()) {
        if (wg_key_from_base64(cfg.preshared_key, terminated(presharedKey.view()).data()) != 0) {
            lastError = "Invalid PresharedKey format";
            log::error("WG: {}", lastError);
            return false;
        }
        cfg.has_preshared_key = 1;
        log::info("WG: PresharedKey configured");
    } else {
        cfg.has_preshared_key = 0;
    }

    tunnelIP = address;
    allowedIps = std::move(allowed);
    log::info("WG: parseConfigFile completed successfully");
    return true;
}

bool WireGuardManager::loadConfig() {
    std::lock_guard<std::mutex> lock(mutex);
    if (connecting)
        return false;
    if (!parseConfigFile(CONFIG_PATH, config))
        return false;
    configLoaded = true;
    return true;
}

bool WireGuardManager::connect() {
    log::info("WG: connect() entered, acquiring lock");
    {
        std::lock_guard<std::mutex> lock(mutex);
        log::info("WG: lock acquired");

        if (connected) {
            log::info("WG: already connected");
            return true;
        }

        if (connecting) {
            log::info("WG: a connect is already in progress");
            return false;
        }

        if (!configLoaded) {
            log::info("WG: parsing config file");
            if (!parseConfigFile(CONFIG_PATH, config)) {
                log::error("WG: parseConfigFile failed: {}", lastError);
                return false;
            }
            configLoaded = true;
            log::info("WG: config loaded successfully");
        }
        connecting = true;
        abandoned = false;
    }

    std::string failure;
    std::shared_ptr<TunnelStack> opened;

    log::info("WG: calling wg_init");
    auto handshaking = WireGuardTunnel::open(config);
    if (!handshaking) {
        failure = "Failed to initialize tunnel";
        log::error("WG: wg_init failed");
    } else {
        log::info("WG: wg_init succeeded, calling wg_connect");
        if (const auto linked = handshaking->connect(); !linked) {
            failure = akira::text::format("Handshake failed: {}", linked.error());
            log::error("WG: wg_connect failed: {}", linked.error());
        } else {
            log::info("WG: wg_connect succeeded, calling wg_start");
            if (const auto running = handshaking->start(); !running) {
                failure = akira::text::format("Failed to start tunnel: {}", running.error());
                log::error("WG: wg_start failed: {}", running.error());
            } else {
                std::array<uint8_t, 4> tunnelBytes{};
                std::memcpy(tunnelBytes.data(), &config.tunnel_ip, tunnelBytes.size());
                auto started = TunnelStack::start(handshaking->handle(),
                    libchiaking::platform::IpAddress::ipv4(tunnelBytes), core.threading(), core.clock());
                if (!started) {
                    failure = "Failed to start the tunnel's network stack";
                    log::error("WG: tunnel stack failed: {}", static_cast<int>(started.error()));
                } else {
                    opened = std::move(started).value();
                }
            }
        }
    }

    std::lock_guard<std::mutex> lock(mutex);
    connecting = false;
    if (opened && abandoned) {
        log::info("WG: disconnected while connecting; dropping the new tunnel");
        opened->stop();
        lastError = "Disconnected while connecting";
        return false;
    }
    if (!opened) {
        lastError = std::move(failure);
        return false;
    }
    tunnel = std::move(handshaking);
    stack = std::move(opened);
    log::info("WG: connected and started successfully");
    connected = true;
    lastError.clear();
    return true;
}

void WireGuardManager::disconnect() {
    std::lock_guard<std::mutex> lock(mutex);
    if (connecting)
        abandoned = true;

    if (stack) {
        stack->stop();
        stack.reset();
    }
    tunnel.reset();
    connected = false;
}

bool WireGuardManager::isConnected() const {
    return connected;
}

std::string WireGuardManager::getTunnelIP() const {
    std::lock_guard<std::mutex> lock(mutex);
    return tunnelIP;
}

std::string WireGuardManager::getLastError() const {
    std::lock_guard<std::mutex> lock(mutex);
    return lastError;
}

auto WireGuardManager::routesFor(const std::string& consoleAddress) const
    -> std::vector<RoutingNetworkProvider::Prefix> {
    using Prefix = RoutingNetworkProvider::Prefix;
    if (const auto address = libchiaking::platform::parse_ip_address(consoleAddress)) {
        if (auto host = Prefix::host(*address)) {
            std::vector<Prefix> routes = allowedIps;
            routes.push_back(*host);
            return routes;
        }
    }
    return allowedRoutes();
}

auto WireGuardManager::allowedRoutes() const -> std::vector<RoutingNetworkProvider::Prefix> {
    using Prefix = RoutingNetworkProvider::Prefix;
    std::vector<Prefix> routes = allowedIps;
    if (routes.empty()) {
        if (auto everything = Prefix::parse("0.0.0.0/0"))
            routes.push_back(*everything);
    }
    return routes;
}

auto WireGuardManager::homeNetwork(const std::string& consoleAddress) -> libchiaking::consoles::HomeNetwork {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connected || !stack)
        return {};
    return libchiaking::consoles::HomeNetwork{std::make_shared<RoutingNetworkProvider>(
        core.network(), core.threading(), core.clock(), stack, routesFor(consoleAddress))};
}

auto WireGuardManager::discoveryNetwork() -> libchiaking::consoles::HomeNetwork {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connected || !stack)
        return {};
    return libchiaking::consoles::HomeNetwork{
        RoutingNetworkProvider::tunnelOnly(core.network(), core.threading(), core.clock(), stack)};
}

auto WireGuardManager::sharedNetwork() -> libchiaking::consoles::HomeNetwork {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connected || !stack)
        return {};
    return libchiaking::consoles::HomeNetwork{
        RoutingNetworkProvider::beside(core.network(), core.threading(), core.clock(), stack, allowedRoutes())};
}

auto WireGuardManager::tunnelAddress() const -> std::optional<libchiaking::platform::IpAddress> {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connected || !stack)
        return std::nullopt;
    return stack->address();
}

auto WireGuardManager::carries(const libchiaking::platform::IpAddress& address) const -> bool {
    std::lock_guard<std::mutex> lock(mutex);
    return connected && stack
        && std::ranges::any_of(allowedRoutes(), [&address](const auto& prefix) { return prefix.contains(address); });
}

auto WireGuardManager::tunnels(const std::string& consoleAddress) const -> bool {
    const auto address = libchiaking::platform::parse_ip_address(consoleAddress);
    if (!address || !address->is_ipv4() || address->is_unspecified() || address->is_loopback())
        return false;
    std::lock_guard<std::mutex> lock(mutex);
    if (!connected || !stack)
        return false;
    return std::ranges::any_of(routesFor(consoleAddress), [&address](const auto& prefix) {
        return prefix.contains(*address);
    });
}

auto WireGuardManager::allowedHosts() const -> std::vector<libchiaking::platform::IpAddress> {
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<libchiaking::platform::IpAddress> hosts;
    if (!connected || !stack)
        return hosts;
    for (const auto& prefix : allowedIps) {
        if (auto host = prefix.singleHost())
            hosts.push_back(*host);
    }
    return hosts;
}

}
