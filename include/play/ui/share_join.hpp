#pragma once

#include <optional>
#include <string>

#include <arisa/composition/observable.hpp>

#include "play/share/share_door.hpp"

namespace akira::play::ui {

class ShareJoin {
public:
    enum class Problem { Address, Code };

    struct View {
        std::string host;
        std::string port;
        std::string code;
        std::optional<Problem> problem;

        friend bool operator==(const View&, const View&) = default;
    };

    explicit ShareJoin(share::ShareDoor& door);

    auto view() const -> const ::arisa::composition::Observable<View>& { return state; }

    void submit(const std::string& host, const std::string& port, const std::string& code);

private:
    share::ShareDoor* door;
    ::arisa::composition::Observable<View> state;
};

}
