#include "Cdsp.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace NativeWorkbench {
namespace {
constexpr std::size_t points = 240u * 240u;
constexpr std::size_t header = 64;
constexpr std::size_t slotBytes = points * 4;
static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);

std::uint32_t read32(std::span<const std::byte> raw, std::size_t offset)
{
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) value |= std::to_integer<std::uint32_t>(raw[offset + i]) << (8 * i);
    return value;
}

void write(SpectrumPacket &packet, std::size_t offset, std::uint64_t value, unsigned width)
{
    for (unsigned i = 0; i < width; ++i)
        packet[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 0xff);
}
} // namespace

SpectrumPacket encodeCdsp(std::span<const std::byte> raw, const SpectrumMetadata &metadata)
{
    if (raw.size() != v5Bytes || read32(raw, 0) != 0x324c4443 ||
        read32(raw, 4) != 0x0504060f || read32(raw, 8) != ((240u << 16) | 240u) ||
        (read32(raw, 16) & 0xf1ff) != 0x700f)
        throw std::invalid_argument("expected complete four-slot CDL5 Profile 7 V5 frame");
    if (!metadata.accumulationSeconds || metadata.accumulationSeconds > 0xffff ||
        (metadata.pose && (!std::isfinite(metadata.pose->azimuth) || !std::isfinite(metadata.pose->elevation))))
        throw std::invalid_argument("CDSP metadata out of range");

    SpectrumPacket packet(cdspBytes);
    write(packet, 0, 0x50534443, 4);
    write(packet, 4, 1, 2);
    write(packet, 6, header, 2);
    std::memcpy(packet.data() + 8, metadata.session.data(), metadata.session.size());
    write(packet, 24, metadata.sequence, 8);
    write(packet, 32, static_cast<std::uint64_t>(metadata.timeMs), 8);
    if (metadata.pose) {
        write(packet, 40, std::bit_cast<std::uint64_t>(metadata.pose->azimuth), 8);
        write(packet, 48, std::bit_cast<std::uint64_t>(metadata.pose->elevation), 8);
    }
    write(packet, 56, metadata.accumulationSeconds, 2);
    write(packet, 58, (metadata.pose ? 1u : 0u) | (metadata.sync ? 2u : 0u), 2);
    write(packet, 60, 4 * slotBytes, 4);
    for (std::size_t i = 0; i < points; ++i)
        for (std::size_t slot = 0; slot < 4; ++slot) {
            const auto src = raw.data() + (i + 1) * 32 + slot * 4;
            std::memcpy(packet.data() + header + slot * slotBytes + i * 4, src, 4);
        }
    return packet;
}

} // namespace NativeWorkbench
