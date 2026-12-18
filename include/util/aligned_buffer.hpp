#pragma once

#include <bit>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>

namespace akira {

class AlignedBuffer {
public:
    static auto allocate(std::size_t size, std::size_t alignment) -> std::optional<AlignedBuffer>
    {
        if (size == 0 || !std::has_single_bit(alignment))
            return std::nullopt;
        const std::size_t rounded = (size + alignment - 1) & ~(alignment - 1);
        auto* storage = static_cast<std::byte*>(std::aligned_alloc(alignment, rounded));
        if (!storage)
            return std::nullopt;
        return AlignedBuffer(storage, rounded);
    }

    auto data() const noexcept -> std::byte* { return storage.get(); }
    auto size() const noexcept -> std::size_t { return length; }
    auto bytes() const noexcept -> std::span<std::byte> { return { storage.get(), length }; }

private:
    struct Free {
        void operator()(std::byte* bytes) const noexcept { std::free(bytes); }
    };

    AlignedBuffer(std::byte* storage, std::size_t length) noexcept
        : storage(storage)
        , length(length)
    {
    }

    std::unique_ptr<std::byte, Free> storage;
    std::size_t length;
};

}
