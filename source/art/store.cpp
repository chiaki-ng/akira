#include "art/store.hpp"

#include <array>
#include <utility>

namespace akira::art {

Store::Store(std::filesystem::path art, std::filesystem::path trophies)
    : artShelf(std::move(art), artMemory, artItem)
    , trophyShelf(std::move(trophies), trophyMemory, trophyItem)
{
}

auto Store::placeOf(Kind kind) -> Place
{
    return kind == Kind::trophy_icon ? Place::trophies : Place::art;
}

auto Store::on(Place place) -> Shelf&
{
    return place == Place::trophies ? trophyShelf : artShelf;
}

auto Store::itemLimit(Kind kind) -> std::size_t
{
    return placeOf(kind) == Place::trophies ? trophyItem : artItem;
}

auto Store::find(const std::string& url) -> std::optional<Bytes>
{
    constexpr std::array places{ Place::trophies, Place::art };
    for (const Place place : places)
        if (auto remembered = on(place).remembered(url))
            return remembered;
    for (const Place place : places)
        if (auto stored = on(place).load(url))
        {
            on(place).remember(url, *stored);
            return stored;
        }
    return std::nullopt;
}

void Store::keep(Kind kind, const std::string& url, const Bytes& bytes)
{
    Shelf& shelf = on(placeOf(kind));
    shelf.remember(url, bytes);
    shelf.save(url, bytes);
}

void Store::clear(Kind kind)
{
    on(placeOf(kind)).clear();
}

}
