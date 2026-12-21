#include "zerotrust/sync/chunking.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <unordered_map>

namespace zerotrust::sync {
namespace {
constexpr std::size_t windowSize = 64;
constexpr std::uint64_t base = 257;

constexpr std::uint64_t windowFactor() {
    std::uint64_t factor = 1;
    for (std::size_t i = 1; i < windowSize; ++i)
        factor *= base;
    return factor;
}

void validate(ChunkOptions options) {
    if (options.minimum < windowSize ||
        options.minimum > options.average ||
        options.average > options.maximum ||
        (options.average & (options.average - 1)) != 0)
        throw std::invalid_argument("Expected 64 <= minimum <= average <= maximum, average a power of two");
}
} // namespace

std::vector<ChunkRange> chunkRanges(std::string_view bytes, ChunkOptions options) {
    validate(options);
    std::vector<ChunkRange> chunks;
    std::array<std::uint64_t, windowSize> window{};
    std::uint64_t fingerprint = 0;
    std::size_t begin = 0;
    constexpr auto factor = windowFactor();

    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto slot = i % windowSize;
        // Unsigned arithmetic intentionally wraps modulo 2^64.
        const auto next = std::uint64_t(static_cast<unsigned char>(bytes[i])) + 1;
        fingerprint = (fingerprint - window[slot] * factor) * base + next;
        window[slot] = next;

        const auto length = i - begin + 1;
        if (length >= options.minimum &&
            ((fingerprint & (options.average - 1)) == 0 || length >= options.maximum)) {
            chunks.push_back({begin, length});
            begin = i + 1;
        }
    }
    if (begin < bytes.size())
        chunks.push_back({begin, bytes.size() - begin});
    return chunks;
}

TransferPlan planTransfer(std::string_view existing, std::string_view target,
                          ChunkOptions options) {
    TransferPlan plan;
    plan.targetSize = target.size();

    // Views are kept only during this call. Hash table matches also check
    // byte equality, so a non-cryptographic lookup collision cannot reuse
    // a different chunk. Never retain a view into the growing payload.
    std::unordered_map<std::string_view, ChunkReference> available;
    for (const auto& chunk : chunkRanges(existing, options)) {
        const auto bytes = existing.substr(chunk.offset, chunk.size);
        available.emplace(bytes, ChunkReference{ChunkSource::Existing,
                                                chunk.offset, chunk.size});
    }
    for (const auto& chunk : chunkRanges(target, options)) {
        const auto bytes = target.substr(chunk.offset, chunk.size);
        const auto found = available.find(bytes);
        if (found != available.end()) {
            plan.chunks.push_back(found->second);
        } else {
            const ChunkReference reference{ChunkSource::Payload,
                                           plan.payload.size(), chunk.size};
            plan.payload.append(bytes);
            plan.chunks.push_back(reference);
            available.emplace(bytes, reference); // Repeated new chunks sent once.
        }
    }
    return plan;
}

std::string reconstruct(std::string_view existing, const TransferPlan& plan) {
    // Validate all ranges and total length before allocating output.
    std::size_t total = 0;
    for (const auto& ref : plan.chunks) {
        std::size_t sourceSize;
        switch (ref.source) {
        case ChunkSource::Existing: sourceSize = existing.size(); break;
        case ChunkSource::Payload: sourceSize = plan.payload.size(); break;
        default: throw std::invalid_argument("Unknown chunk source");
        }
        if (ref.size == 0 || ref.offset > sourceSize ||
            ref.size > sourceSize - ref.offset || total > plan.targetSize ||
            ref.size > plan.targetSize - total)
            throw std::invalid_argument("Invalid chunk reference");
        total += ref.size;
    }
    if (total != plan.targetSize)
        throw std::invalid_argument("Plan size does not match target size");

    std::string output;
    output.reserve(total);
    for (const auto& ref : plan.chunks) {
        const std::string_view source = ref.source == ChunkSource::Existing
            ? existing : std::string_view(plan.payload);
        output.append(source.substr(ref.offset, ref.size));
    }
    return output;
}

} // namespace zerotrust::sync
