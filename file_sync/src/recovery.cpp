#include "zerotrust/sync/recovery.hpp"

#include <fstream>
#include <set>
#include <stdexcept>

namespace zerotrust::sync {
namespace fs = std::filesystem;

namespace {
// Reserve a private staging directory alongside the final path. Never
// truncate a pre-existing .part file, even after an earlier process died.
class StagingFile {
public:
    explicit StagingFile(const fs::path& target) {
        for (unsigned i = 0; i < 1000; ++i) {
            folder = target.parent_path() / (".sync-stage-" + std::to_string(i));
            if (folder == target) continue;
            if (fs::create_directory(folder)) {
                path = folder / "data";
                return;
            }
        }
        throw std::runtime_error("No free staging directory");
    }

    void write(std::string_view bytes) const {
        std::ofstream out(path, std::ios::binary);
        out.exceptions(std::ios::failbit | std::ios::badbit);
        if (!bytes.empty()) out.write(bytes.data(), bytes.size());
        out.close();
    }

    ~StagingFile() {
        std::error_code ignored;
        fs::remove(path, ignored);
        fs::remove(folder, ignored);
    }

    fs::path path;
private:
    fs::path folder;
};

std::optional<std::string> readExact(const fs::path& path, std::size_t size) {
    std::error_code error;
    if (!fs::is_regular_file(fs::symlink_status(path, error)) ||
        fs::file_size(path, error) != size || error)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    std::string bytes(size, '\0');
    if (!in.read(bytes.data(), size) || in.peek() != std::char_traits<char>::eof() || in.bad())
        return std::nullopt;
    return bytes;
}

void requireUnused(const fs::path& destination) {
    if (fs::symlink_status(destination).type() != fs::file_type::not_found)
        throw std::runtime_error("Refusing to overwrite " + destination.string());
}
} // namespace

ChunkCache::ChunkCache(const fs::path& directory) : root(directory) {
    fs::create_directories(root);
    if (!fs::is_directory(fs::symlink_status(root)))
        throw std::runtime_error("Expected a dedicated cache directory");
}

std::optional<std::string> ChunkCache::load(const ChunkInfo& chunk) const {
    auto bytes = readExact(root / hexDigest(chunk.hash), chunk.size);
    if (!bytes || !verifyChunk(*bytes, chunk)) return std::nullopt;
    return bytes;
}

void ChunkCache::store(const ChunkInfo& chunk, std::string_view bytes) const {
    if (!verifyChunk(bytes, chunk))
        throw std::invalid_argument("Received chunk failed verification");
    const auto target = root / hexDigest(chunk.hash);
    StagingFile staged(target);
    staged.write(bytes);
    // Replace a damaged entry without ever writing through a link.
    fs::rename(staged.path, target);
}

void publishVerified(const fs::path& destination, std::string_view bytes,
                     const FileManifest& expected) {
    requireUnused(destination);
    StagingFile staged(destination);
    staged.write(bytes);
    const auto disk = readExact(staged.path, expected.fileSize);
    if (!disk || makeManifest(*disk).root != expected.root)
        throw std::invalid_argument("Staged file failed Merkle verification");
    // A hard link publishes the verified file in one operation and fails
    // if another writer created the destination during verification.
    fs::create_hard_link(staged.path, destination);
}

TransferProgress resumeTransfer(
    std::string_view existing, const FileManifest& sender,
    const ChunkCache& cache, const fs::path& destination,
    const std::function<std::string(const MissingChunk&)>& fetch,
    std::optional<std::size_t> limit) {
    requireUnused(destination);
    const auto parent = fs::absolute(destination).parent_path();
    if (fs::equivalent(parent, cache.directory()))
        throw std::invalid_argument("Destination must be outside the cache");

    const auto receiver = makeManifest(existing);
    const auto requests = missingChunks(receiver, sender);
    std::set<Digest> distinct;
    for (const auto& chunk : sender.chunks) distinct.insert(chunk.hash);
    TransferProgress progress;
    progress.local = distinct.size() - requests.size();

    std::string payload;
    for (const auto& request : requests) {
        if (auto bytes = cache.load(request.info)) {
            ++progress.cached;
            payload.append(*bytes);
        } else if (!limit || progress.received < *limit) {
            const auto received = fetch(request);
            cache.store(request.info, received);
            ++progress.received;
            payload.append(received);
        } else {
            ++progress.remaining;
        }
    }
    if (progress.remaining == 0) {
        const auto output = reconstructVerified(existing, receiver, sender, payload);
        publishVerified(destination, output, sender);
    }
    return progress;
}

} // namespace zerotrust::sync
