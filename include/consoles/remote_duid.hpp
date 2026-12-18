#pragma once

#include <optional>
#include <string>
#include <utility>

#include <libchiaking/consoles_types.hpp>

namespace akira::consoles {

class RemoteDuid {
public:
    RemoteDuid() = default;

    explicit RemoteDuid(libchiaking::consoles::DeviceUid uid)
        : known(uid)
        , spelling(uid.text())
    {
    }

    static auto stored(std::string text) -> RemoteDuid
    {
        RemoteDuid read;
        read.known = libchiaking::consoles::DeviceUid::parse(text);
        read.spelling = std::move(text);
        return read;
    }

    auto uid() const -> const std::optional<libchiaking::consoles::DeviceUid>& { return known; }
    auto text() const -> const std::string& { return spelling; }

private:
    std::optional<libchiaking::consoles::DeviceUid> known;
    std::string spelling;
};

}
