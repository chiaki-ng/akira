#ifndef AKIRA_AV_WRAPPERS_HPP
#define AKIRA_AV_WRAPPERS_HPP

#include <cstddef>
#include <memory>
#include <utility>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/buffer.h>
#include <libavutil/frame.h>
}

class AVBufferHandle {
public:
    AVBufferHandle() = default;
    explicit AVBufferHandle(std::size_t size) : buffer(av_buffer_alloc(size)) {}
    AVBufferHandle(AVBufferHandle&& other) noexcept : buffer(std::exchange(other.buffer, nullptr)) {}
    AVBufferHandle& operator=(AVBufferHandle&& other) noexcept
    {
        if (this != &other)
        {
            av_buffer_unref(&buffer);
            buffer = std::exchange(other.buffer, nullptr);
        }
        return *this;
    }
    AVBufferHandle(const AVBufferHandle&) = delete;
    AVBufferHandle& operator=(const AVBufferHandle&) = delete;
    ~AVBufferHandle() { av_buffer_unref(&buffer); }

    explicit operator bool() const { return buffer != nullptr; }
    AVBufferRef* get() const { return buffer; }
    std::byte* data() const { return reinterpret_cast<std::byte*>(buffer->data); }

private:
    AVBufferRef* buffer = nullptr;
};

template <class Value, void (*Release)(Value**)>
class AVOwned {
public:
    AVOwned() = default;
    explicit AVOwned(Value* adopted) noexcept
        : held(adopted)
    {
    }

    explicit operator bool() const noexcept { return held != nullptr; }
    Value* get() const noexcept { return held.get(); }
    Value* operator->() const noexcept { return held.get(); }
    Value* release() noexcept { return held.release(); }
    void reset(Value* adopted = nullptr) noexcept { held.reset(adopted); }

private:
    struct Releaser {
        void operator()(Value* value) const noexcept { Release(&value); }
    };

    std::unique_ptr<Value, Releaser> held;
};

using AVPacketHandle = AVOwned<AVPacket, av_packet_free>;
using AVFrameHandle = AVOwned<AVFrame, av_frame_free>;
using AVCodecContextHandle = AVOwned<AVCodecContext, avcodec_free_context>;
using AVBufferRefHandle = AVOwned<AVBufferRef, av_buffer_unref>;

#endif // AKIRA_AV_WRAPPERS_HPP
