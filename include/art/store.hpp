#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>

#include "art/kind.hpp"
#include "art/shelf.hpp"

namespace akira::art {

class Store {
public:
    using Bytes = Shelf::Bytes;

    static constexpr const char* artDirectory = "sdmc:/switch/akira/cache/art";
    static constexpr const char* trophyDirectory = "sdmc:/switch/akira/cache/trophies/icons";

    Store(std::filesystem::path art = artDirectory, std::filesystem::path trophies = trophyDirectory);

    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;

    auto find(const std::string& url) -> std::optional<Bytes>;
    void keep(Kind kind, const std::string& url, const Bytes& bytes);
    void clear(Kind kind);
    static auto itemLimit(Kind kind) -> std::size_t;

private:
    enum class Place { art, trophies };

    static constexpr std::size_t artMemory = 4 * 1024 * 1024;
    static constexpr std::size_t artItem = 4 * 1024 * 1024;
    static constexpr std::size_t trophyMemory = 12 * 1024 * 1024;
    static constexpr std::size_t trophyItem = 2 * 1024 * 1024;

    static auto placeOf(Kind kind) -> Place;
    auto on(Place place) -> Shelf&;

    Shelf artShelf;
    Shelf trophyShelf;
};

}
