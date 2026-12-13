#pragma once

#include <optional>
#include <string>

#include <libchiaking/catalog_types.hpp>

#include "art/kind.hpp"

namespace akira::art {

class Address {
public:
    Address(std::string url, Kind kind);

    auto url() const -> const std::string& { return fetched; }
    auto kind() const -> Kind { return purpose; }
    auto empty() const -> bool { return fetched.empty(); }

    friend bool operator==(const Address&, const Address&) = default;

private:
    static auto boxOf(Kind kind) -> std::optional<libchiaking::catalog::ImageBox>;
    static auto sized(std::string url, Kind kind) -> std::string;

    std::string fetched;
    Kind purpose;
};

}
