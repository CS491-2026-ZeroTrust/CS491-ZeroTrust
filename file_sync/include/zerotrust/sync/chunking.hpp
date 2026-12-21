#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace zerotrust::sync {

struct ChunkRange {
    std::size_t offset;
    std::size_t size;
};

struct ChunkOptions {
    std::size_t minimum = 16 * 1024;
    std::size_t average = 64 * 1024; // Power of two
    std::size_t maximum = 256 * 1024;
};

// Find content-defined boundaries. The rolling fingerprint used here is
// non-cryptographic and is never used for identity or integrity checks.
std::vector<ChunkRange> chunkRanges(std::string_view bytes,
                                    ChunkOptions options = {});

enum class ChunkSource { Existing, Payload };

struct ChunkReference {
    ChunkSource source;
    std::size_t offset;
    std::size_t size;
};

struct TransferPlan {
    std::size_t targetSize = 0;
    std::vector<ChunkReference> chunks;
    std::string payload;
};

// Local proof of concept: both versions are available to the planner.
// Existing chunks are matched by exact byte equality. In the networked
// implementation, replace this lookup with authenticated chunk manifests
// and verify each received chunk and the Merkle root before publishing.
TransferPlan planTransfer(std::string_view existing, std::string_view target,
                          ChunkOptions options = {});

// Reconstruct bytes in memory from a plan created for this existing version.
// Checks structural bounds only. It does not authenticate the payload.
std::string reconstruct(std::string_view existing, const TransferPlan& plan);

} // namespace zerotrust::sync
