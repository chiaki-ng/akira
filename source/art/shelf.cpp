#include "art/shelf.hpp"

#include "log/log.hpp"
#include "util/text_format.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

namespace akira::art {

Shelf::Shelf(std::filesystem::path directory, std::size_t memoryLimit, std::size_t itemLimit)
    : directory(std::move(directory))
    , memoryLimit(memoryLimit)
    , itemLimit(itemLimit)
{
}

std::optional<Shelf::Bytes> Shelf::remembered(const std::string& url) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);
    const auto entry = memory.find(url);
    if (entry == memory.end())
        return std::nullopt;
    return entry->second;
}

void Shelf::remember(const std::string& url, const Bytes& bytes)
{
    std::lock_guard<std::mutex> lock(memoryMutex);
    if (memory.try_emplace(url, bytes).second)
    {
        memoryBytes += bytes.size();
        order.push_back(url);
    }
    while (memoryBytes > memoryLimit && !order.empty())
    {
        const std::string oldest = std::move(order.front());
        order.pop_front();
        if (oldest == url)
            continue;
        if (const auto entry = memory.find(oldest); entry != memory.end())
        {
            memoryBytes -= entry->second.size();
            memory.erase(entry);
        }
    }
}

std::size_t Shelf::rememberedBytes() const
{
    std::lock_guard<std::mutex> lock(memoryMutex);
    return memoryBytes;
}

std::filesystem::path Shelf::pathFor(const std::string& url) const
{
    return directory / fileNameOf(url);
}

auto Shelf::fileNameOf(std::string_view url) -> std::string
{
    const std::uint64_t hash = std::ranges::fold_left(url, fnvOffset,
        [](std::uint64_t running, char c) { return (running ^ static_cast<unsigned char>(c)) * fnvPrime; });
    return akira::text::format("{:016x}.img", hash);
}

auto Shelf::prepared() -> bool
{
    std::lock_guard<std::mutex> lock(diskMutex);
    if (disk == Disk::unprepared)
    {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        disk = Disk::ready;
    }
    return disk == Disk::ready;
}

bool Shelf::savesToDisk() const
{
    std::lock_guard<std::mutex> lock(diskMutex);
    return disk != Disk::off;
}

std::optional<Shelf::Bytes> Shelf::load(const std::string& url)
{
    prepared();
    const std::filesystem::path path = pathFor(url);
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > itemLimit)
        return std::nullopt;
    std::ifstream stream(path, std::ios::binary);
    Bytes bytes(static_cast<std::size_t>(size));
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        return std::nullopt;
    return bytes;
}

void Shelf::save(const std::string& url, const Bytes& bytes)
{
    std::shared_lock<std::shared_mutex> writing(clearing);
    if (!prepared())
        return;
    const std::filesystem::path path = pathFor(url);
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    std::error_code error;
    if (!written(temporary, bytes))
    {
        std::filesystem::remove(temporary, error);
        writing.unlock();
        turnOff(akira::text::format("could not write {}", temporary.string()));
        return;
    }
    std::filesystem::remove(path, error);
    std::filesystem::rename(temporary, path, error);
    if (error)
    {
        std::filesystem::remove(temporary, error);
        writing.unlock();
        turnOff(akira::text::format("could not replace {}", path.string()));
    }
}

auto Shelf::written(const std::filesystem::path& path, const Bytes& bytes) -> bool
{
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    stream.close();
    return static_cast<bool>(stream);
}

void Shelf::turnOff(const std::string& reason)
{
    {
        std::lock_guard<std::mutex> lock(diskMutex);
        if (disk == Disk::off)
            return;
        disk = Disk::off;
    }
    log::error("Art: disk cache in {} disabled for this session ({}); art will still load from memory",
        directory.string(), reason);
}

void Shelf::clear()
{
    {
        std::unique_lock<std::shared_mutex> emptying(clearing);
        std::lock_guard<std::mutex> lock(diskMutex);
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
        if (disk == Disk::ready)
            disk = Disk::unprepared;
    }
    std::lock_guard<std::mutex> lock(memoryMutex);
    memory.clear();
    order.clear();
    memoryBytes = 0;
}

}
