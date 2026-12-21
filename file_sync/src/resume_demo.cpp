#include "zerotrust/sync/recovery.hpp"

#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace zerotrust::sync;

namespace {
std::string fixture(const fs::path& path, bool updated) {
    std::mt19937 rng(491);
    std::string bytes(2 * 1024 * 1024, '\0');
    for (auto& c : bytes) c = static_cast<char>(rng() & 255);
    if (updated) {
        for (std::size_t i = bytes.size() / 2; i < bytes.size(); ++i)
            bytes[i] = static_cast<char>(rng() & 255);
    }
    if (!fs::exists(path)) publishVerified(path, bytes, makeManifest(bytes));

    // An existing fixture must match the same transfer on every run.
    std::ifstream file(path, std::ios::binary);
    std::string input(bytes.size(), '\0');
    if (!file.read(input.data(), input.size()) || file.peek() != EOF || input != bytes)
        throw std::runtime_error("Unexpected demo input, use a fresh directory: " + path.string());
    return input;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3 && argc != 4) {
            std::cerr << "Usage: resume_demo DATA_DIRECTORY OUTPUT_FILE [MAX_NEW_CHUNKS]\n";
            return 2;
        }
        std::optional<std::size_t> limit;
        if (argc == 4) {
            const std::string_view arg(argv[3]);
            std::size_t value = 0;
            const auto end = arg.data() + arg.size();
            const auto parsed = std::from_chars(arg.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
                throw std::invalid_argument("Expected a non-negative chunk limit");
            limit = value;
        }

        std::cout << "ZeroTrust | local recovery simulation (no network)\n";
        const fs::path directory(argv[1]), destination(argv[2]);
        fs::create_directories(directory);
        const auto existing = fixture(directory / "original.bin", false);
        const auto updated = fixture(directory / "updated.bin", true);
        const auto sender = makeManifest(updated);
        const ChunkCache cache(directory / "cache");
        const auto result = resumeTransfer(existing, sender, cache, destination,
            [&](const MissingChunk& chunk) {
                return updated.substr(chunk.offset, chunk.info.size);
            }, limit);

        const auto ready = result.local + result.cached + result.received;
        const auto total = ready + result.remaining;
        const double percent = total ? 100.0 * ready / total : 100.0;
        std::cout << "File size: " << sender.fileSize << " bytes\n"
                  << "Total chunks: " << sender.chunks.size() << "\n"
                  << "Previously available in original: " << result.local << "\n"
                  << "Verified cached chunks reused: " << result.cached << "\n"
                  << "Newly processed chunks: " << result.received << "\n"
                  << "Remaining missing chunks: " << result.remaining << "\n"
                  << "Progress (distinct chunks): " << std::fixed << std::setprecision(1)
                  << percent << "%\n"
                  << "Expected Merkle root: " << hexDigest(sender.root) << "\n";
        if (result.remaining) {
            std::cout << "Deliberately paused. Final Merkle verification pending. No output published.\n";
        } else {
            std::cout << "Final Merkle verification: PASS\nOutput: " << destination << "\n";
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Transfer failed: " << e.what() << '\n';
        return 1;
    }
}
