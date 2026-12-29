#pragma once

namespace akira::play {

class StreamLink {
public:
    virtual ~StreamLink() = default;

    virtual void leave(bool restConsole) = 0;
    virtual void setInputSuppressed(bool suppressed) = 0;
    virtual auto streaming() const -> bool = 0;
};

}
