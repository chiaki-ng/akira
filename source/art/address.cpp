#include "art/address.hpp"

#include <utility>

namespace akira::art {

using libchiaking::catalog::ImageBox;
using libchiaking::catalog::ImageRef;

Address::Address(std::string url, Kind kind)
    : fetched(sized(std::move(url), kind))
    , purpose(kind)
{
}

auto Address::sized(std::string url, Kind kind) -> std::string
{
    const std::optional<ImageBox> box = boxOf(kind);
    if (!box)
        return url;
    const std::optional<ImageRef> image = ImageRef::at(url);
    return image ? image->sized(*box).url() : url;
}

auto Address::boxOf(Kind kind) -> std::optional<ImageBox>
{
    switch (kind)
    {
        case Kind::cover: return ImageBox{ .width = 440 };
        case Kind::backdrop: return ImageBox{ .width = 1280 };
        case Kind::logo: return ImageBox{ .width = 640 };
        case Kind::banner_background: return ImageBox{ .width = 1920 };
        case Kind::banner_hero: return ImageBox{ .width = 1440 };
        case Kind::banner_logo: return ImageBox{ .width = 1024 };
        case Kind::trophy_icon: return ImageBox{ .width = 240, .height = 240 };
        case Kind::avatar:
        case Kind::rating_icon:
        case Kind::project_logo: return std::nullopt;
    }
    return std::nullopt;
}

}
