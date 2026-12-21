#include "zerotrust/sync/manifest.hpp"

#include <botan/hash.h>
#include <botan/hex.h>

#include <map>
#include <stdexcept>
#include <utility>

namespace zerotrust::sync {
namespace {
Digest sha256(std::string_view bytes) {
    auto hash = Botan::HashFunction::create_or_throw("SHA-256");
    hash->update(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
    Digest result{};
    hash->final(result.data());
    return result;
}

void appendDigest(std::string& bytes, const Digest& digest) {
    bytes.append(reinterpret_cast<const char*>(digest.data()), digest.size());
}

} // namespace

void validateManifest(const FileManifest& file) {
    auto remaining = file.fileSize;
    for (const auto& chunk : file.chunks) {
        if (chunk.size == 0 || chunk.size > remaining)
            throw std::invalid_argument("Invalid manifest chunk size");
        remaining -= chunk.size;
    }
    if (remaining != 0 || merkleRoot(file.chunks) != file.root)
        throw std::invalid_argument("Manifest length or root mismatch");
}

std::string hexDigest(const Digest& hash) {
    return Botan::hex_encode(hash.data(), hash.size(), false);
}

Digest merkleRoot(const std::vector<ChunkInfo>& chunks) {
    if (chunks.empty()) return sha256("\x02");

    std::vector<Digest> level;
    for (const auto& chunk : chunks) {
        // Leaf: 00 || unsigned 64-bit big-endian size || raw chunk digest.
        std::string leaf(1, '\x00');
        const std::uint64_t size = chunk.size;
        for (int shift = 56; shift >= 0; shift -= 8)
            leaf.push_back(static_cast<char>((size >> shift) & 255));
        appendDigest(leaf, chunk.hash);
        level.push_back(sha256(leaf));
    }

    while (level.size() > 1) {
        std::vector<Digest> next;
        for (std::size_t i = 0; i < level.size(); i += 2) {
            if (i + 1 == level.size()) {
                next.push_back(level[i]); // Promote the unpaired node unchanged.
                break;
            }
            std::string parent(1, '\x01');
            appendDigest(parent, level[i]);
            appendDigest(parent, level[i + 1]);
            next.push_back(sha256(parent));
        }
        level = std::move(next);
    }
    return level.front();
}

FileManifest makeManifest(std::string_view bytes, ChunkOptions options) {
    FileManifest file;
    file.fileSize = bytes.size();
    for (const auto& range : chunkRanges(bytes, options))
        file.chunks.push_back({sha256(bytes.substr(range.offset, range.size)), range.size});
    file.root = merkleRoot(file.chunks);
    return file;
}

bool verifyChunk(std::string_view bytes, const ChunkInfo& expected) {
    return !bytes.empty() && bytes.size() == expected.size && sha256(bytes) == expected.hash;
}

std::vector<MissingChunk> missingChunks(const FileManifest& receiver,
                                        const FileManifest& sender) {
    validateManifest(receiver);
    validateManifest(sender);
    std::map<Digest, std::size_t> known;
    auto remember = [&](const ChunkInfo& chunk) {
        const auto [it, added] = known.emplace(chunk.hash, chunk.size);
        if (it->second != chunk.size)
            throw std::invalid_argument("Conflicting sizes for the same hash");
        return added;
    };
    for (const auto& chunk : receiver.chunks) remember(chunk);
    std::vector<MissingChunk> missing;
    std::size_t offset = 0;
    for (const auto& chunk : sender.chunks) {
        if (remember(chunk)) missing.push_back({offset, chunk});
        offset += chunk.size;
    }
    return missing;
}

std::string reconstructVerified(std::string_view existing,
                                const FileManifest& receiver,
                                const FileManifest& sender,
                                std::string_view payload,
                                ChunkOptions options) {
    if (existing.size() != receiver.fileSize)
        throw std::invalid_argument("Receiver file size changed");
    const auto missing = missingChunks(receiver, sender);
    std::map<Digest, std::string_view> available;
    std::size_t offset = 0;
    for (const auto& chunk : receiver.chunks) {
        available.emplace(chunk.hash, existing.substr(offset, chunk.size));
        offset += chunk.size;
    }

    for (const auto& request : missing) {
        const auto& chunk = request.info;
        const auto bytes = payload.substr(0, chunk.size);
        if (!verifyChunk(bytes, chunk))
            throw std::invalid_argument("Received chunk failed verification");
        available.emplace(chunk.hash, bytes);
        payload.remove_prefix(chunk.size);
    }
    if (!payload.empty())
        throw std::invalid_argument("Unexpected payload");
    std::string output;
    for (const auto& chunk : sender.chunks)
        output.append(available.at(chunk.hash));
    // Re-chunk the actual output, including all locally reused bytes.
    if (output.size() != sender.fileSize || makeManifest(output, options).root != sender.root)
        throw std::invalid_argument("Reconstructed file failed verification");
    return output;
}

} // namespace zerotrust::sync
