#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

#if defined(__SWITCH2__)
#include <drako3d.hpp>
#else
#include <deko3d.hpp>
#endif

namespace akira::platform::deko3d {

class GpuBuffer {
public:
    enum class Kind : std::uint8_t {
        code,
        image,
        data,
    };

    class Backing {
    public:
        virtual ~Backing() = default;

        virtual auto memblock() const -> DkMemBlock = 0;
        virtual auto offset() const -> std::uint32_t = 0;
        virtual auto size() const -> std::uint32_t = 0;
        virtual auto gpuAddress() const -> DkGpuAddr = 0;
        virtual auto cpuBytes() const -> std::span<std::byte> = 0;
    };

    GpuBuffer() = default;
    explicit GpuBuffer(std::unique_ptr<Backing> backing)
        : m_backing(std::move(backing))
    {
    }

    auto valid() const -> bool { return m_backing != nullptr; }
    auto memblock() const -> DkMemBlock { return m_backing->memblock(); }
    auto offset() const -> std::uint32_t { return m_backing->offset(); }
    auto size() const -> std::uint32_t { return m_backing->size(); }
    auto gpuAddress() const -> DkGpuAddr { return m_backing->gpuAddress(); }
    auto cpuBytes() const -> std::span<std::byte> { return m_backing->cpuBytes(); }

private:
    std::unique_ptr<Backing> m_backing;
};

}
