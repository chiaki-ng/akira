#include "platform/video/drako3d/output_memory.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>

#include "util/aligned_buffer.hpp"

namespace akira::platform::drako3d
{

class HostOutputMemory::Block final : public viddec::OutputBlock
{
public:
    Block(AlignedBuffer storage, viddec::OutputHandle handle)
        : m_storage(std::move(storage)), m_handle(handle)
    {
    }

    std::span<std::byte> bytes() const override { return m_storage.bytes(); }
    viddec::OutputHandle handle() const override { return m_handle; }

private:
    AlignedBuffer m_storage;
    viddec::OutputHandle m_handle;
};

std::expected<std::unique_ptr<viddec::OutputBlock>, viddec::OutputFailure> HostOutputMemory::allocate(std::uint64_t size,
    std::uint64_t alignment)
{
    std::optional<AlignedBuffer> storage = AlignedBuffer::allocate(size, std::max(alignment, PageSize));
    if (!storage)
        return std::unexpected(viddec::OutputFailure{"aligned_alloc", static_cast<std::int64_t>(size)});
    return std::make_unique<Block>(std::move(*storage), viddec::OutputHandle{m_next_handle++});
}

}
