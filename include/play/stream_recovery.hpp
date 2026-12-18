#pragma once

#include <optional>
#include <string>

#include <libchiaking/play_types.hpp>

namespace akira::play {

class StreamRecovery {
public:
    enum class LoginPinStep { SubmitSaved, Ask };

    static LoginPinStep loginPin(bool previousWrong, const std::string& savedPin, bool connected);
    static bool watchesFocus(bool intentionalDisconnect, bool autoReconnect, bool sessionStarted);
    static bool sessionAlive(std::optional<libchiaking::play::SessionState> state);
    static bool lost(bool streamActive, bool alive);
};

}
