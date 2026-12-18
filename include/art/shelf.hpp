#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace akira::art {

class Shelf {
public:
    using Bytes = std::vector<std::byte>;

    Shelf(std::filesystem::path directory, std::size_t memoryLimit, std::size_t itemLimit);

    Shelf(const Shelf&) = delete;
    Shelf& operator=(const Shelf&) = delete;

    std::optional<Bytes> remembered(const std::string& url) const;
    void remember(const std::string& url, const Bytes& bytes);
    std::size_t rememberedBytes() const;

    std::optional<Bytes> load(const std::string& url);
    void save(const std::string& url, const Bytes& bytes);
    bool savesToDisk() const;

    void clear();

    std::filesystem::path pathFor(const std::string& url) const;

private:
    enum class Disk { unprepared, ready, off };

    static constexpr std::uint64_t fnvOffset = 1469598103934665603ULL;
    static constexpr std::uint64_t fnvPrime = 1099511628211ULL;

    static auto fileNameOf(std::string_view url) -> std::string;
    static auto written(const std::filesystem::path& path, const Bytes& bytes) -> bool;

    auto prepared() -> bool;
    void turnOff(const std::string& reason);

    const std::filesystem::path directory;
    const std::size_t memoryLimit;
    const std::size_t itemLimit;

    std::shared_mutex clearing;
    mutable std::mutex diskMutex;
    Disk disk = Disk::unprepared;

    mutable std::mutex memoryMutex;
    std::unordered_map<std::string, Bytes> memory;
    std::deque<std::string> order;
    std::size_t memoryBytes = 0;
};

}
