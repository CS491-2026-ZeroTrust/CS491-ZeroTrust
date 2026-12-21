#pragma once

#include "zerotrust/sync/manifest.hpp"

#include <filesystem>
#include <functional>
#include <optional>

namespace zerotrust::sync {

class ChunkCache {
public:
    explicit ChunkCache(const std::filesystem::path& directory);
    std::optional<std::string> load(const ChunkInfo& chunk) const;
    void store(const ChunkInfo& chunk, std::string_view bytes) const;
    const std::filesystem::path& directory() const { return root; }

private:
    std::filesystem::path root;
};

// Stage and verify the bytes on disk before creating a new destination.
void publishVerified(const std::filesystem::path& destination,
                     std::string_view bytes, const FileManifest& expected);

struct TransferProgress {
    std::size_t local = 0;
    std::size_t cached = 0;
    std::size_t received = 0;
    std::size_t remaining = 0;
};

// The limit applies only to calls to fetch. Counts refer to distinct hashes.
TransferProgress resumeTransfer(
    std::string_view existing, const FileManifest& sender,
    const ChunkCache& cache, const std::filesystem::path& destination,
    const std::function<std::string(const MissingChunk&)>& fetch,
    std::optional<std::size_t> limit = std::nullopt);

} // namespace zerotrust::sync
