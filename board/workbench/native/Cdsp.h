#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace NativeWorkbench {

struct WorldAngles {
    double azimuth;
    double elevation;
};

struct SpectrumMetadata {
    std::array<std::byte, 16> session;
    std::uint64_t sequence;
    std::int64_t timeMs;
    unsigned accumulationSeconds;
    std::optional<WorldAngles> pose;
    bool sync;
};

inline constexpr std::size_t v5Bytes = (240u * 240u + 1u) * 32u;
inline constexpr std::size_t cdspBytes = 64u + 4u * 240u * 240u * 4u;
using SpectrumPacket = std::vector<std::byte>;

[[nodiscard]] SpectrumPacket encodeCdsp(std::span<const std::byte> raw, const SpectrumMetadata &metadata);

} // namespace NativeWorkbench
