#pragma once

#include <memory>
#include <mutex>
#include <vector>

#include <libchiaking/kakusan.hpp>

namespace akira::play::share {

class ForwardedPorts {
public:
    using List = std::vector<libchiaking::kakusan::ForwardedPort>;

    void set(List ports);
    auto lister() const -> libchiaking::kakusan::ForwardedPorts;

private:
    struct Shared {
        std::mutex mutex;
        List ports;
    };

    std::shared_ptr<Shared> shared = std::make_shared<Shared>();
};

}
