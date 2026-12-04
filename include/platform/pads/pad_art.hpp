#pragma once

#include "platform/pads/pad.hpp"

namespace akira::platform {

class PadArt {
public:
    static auto path(const PadDescription& pad) -> const char*
    {
        if (pad.kind == PadPathKind::JoyCon)
            return pad.style == HidNpadStyleTag_NpadHandheld ? "img/pads/switch_handheld.png" : "img/pads/switch_joycons.png";
        return "img/pads/switch_pro.png";
    }

    static auto twoBatteries(const PadDescription& pad) -> bool { return pad.kind == PadPathKind::JoyCon; }
};

}
