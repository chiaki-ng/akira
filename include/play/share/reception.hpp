#pragma once

#include <expected>
#include <optional>

#include "play/share/guest.hpp"
#include "play/share/note.hpp"

namespace akira::play::share {

class Reception {
public:
    enum class Turned { Full, NotReady };

    virtual ~Reception() = default;

    [[nodiscard]] virtual auto admit() -> std::expected<GuestId, Turned> = 0;
    virtual void received(GuestId guest, const Note& note) = 0;
    virtual auto noteFor(GuestId guest) const -> std::optional<Note> = 0;
};

}
