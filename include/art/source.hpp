#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

#include "art/address.hpp"

namespace akira::art {

class Source {
public:
    using Bytes = std::vector<std::byte>;
    using Delivery = std::function<void(std::optional<Bytes>)>;

    virtual ~Source() = default;

    virtual void fetch(const Address& address, Delivery done) = 0;
};

}
