#pragma once

#include "zerotrust/sync/chunking.hpp"

#include <array>
#include <cstdint>

namespace zerotrust::sync {

using Digest = std::array<std::uint8_t, 32>;

struct ChunkInfo {
    Digest hash;
    std::size_t size;
};

struct FileManifest {
    std::size_t fileSize = 0;
    std::vector<ChunkInfo> chunks;
    Digest root{};
};

std::string hexDigest(const Digest& hash);
Digest merkleRoot(const std::vector<ChunkInfo>& chunks);
FileManifest makeManifest(std::string_view bytes, ChunkOptions options = {});
void validateManifest(const FileManifest& file);
bool verifyChunk(std::string_view bytes, const ChunkInfo& expected);

struct MissingChunk {
    std::size_t offset;
    ChunkInfo info;
};

// Returns sender ranges in first-occurrence order, once per missing hash.
// Invalid manifests and failed verification throw std::invalid_argument.
std::vector<MissingChunk> missingChunks(const FileManifest& receiver,
                                        const FileManifest& sender);

// Payload concatenates the ranges returned by missingChunks. The caller
// must supply a trusted sender manifest and the sender's chunking options.
std::string reconstructVerified(std::string_view existing,
                                const FileManifest& receiver,
                                const FileManifest& sender,
                                std::string_view payload,
                                ChunkOptions options = {});

} // namespace zerotrust::sync
