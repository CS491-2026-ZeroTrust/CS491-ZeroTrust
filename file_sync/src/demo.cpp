#include "zerotrust/sync/chunking.hpp"
#ifdef FILE_SYNC_HAS_BOTAN
#include "zerotrust/sync/manifest.hpp"
#endif

#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

namespace {
constexpr std::size_t MiB = 1024 * 1024;
constexpr std::size_t maximumInput = 128 * MiB;

std::string loadFile(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error(std::string("Cannot open input: ") + path);
    const auto size = in.tellg();
    if (size < 0 || size > static_cast<std::streamoff>(maximumInput))
        throw std::runtime_error("Demo supports files up to 128 MiB");
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error(std::string("Cannot read input: ") + path);
    return bytes;
}

std::string fixture(std::size_t n) {
    std::mt19937 rng(491);
    std::string data(n, '\0');
    for (char& c : data) c = static_cast<char>(rng() & 255);
    return data;
}

bool run(std::string_view oldVersion, std::string_view newVersion) {
    using namespace zerotrust::sync;
#ifdef FILE_SYNC_HAS_BOTAN
    const auto receiver = makeManifest(oldVersion);
    const auto sender = makeManifest(newVersion);
    const auto missing = missingChunks(receiver, sender);
    std::string payload;
    for (const auto& range : missing)
        payload.append(newVersion.substr(range.offset, range.info.size));
    const auto recovered = reconstructVerified(oldVersion, receiver, sender, payload);
    const auto count = sender.chunks.size();
    const auto payloadSize = payload.size();
    std::cout << "Merkle root (SHA-256):    " << hexDigest(sender.root) << "\n"
              << "Unique missing chunks:    " << missing.size() << "\n"
              << "Chunk and root checks:    PASS\n";
#else
    std::cout << "Chunking only. Botan verification disabled.\n";
    const auto plan = planTransfer(oldVersion, newVersion);
    const auto count = plan.chunks.size();
    const auto payloadSize = plan.payload.size();
    std::size_t reused = 0;
    for (const auto& ref : plan.chunks)
        if (ref.source == ChunkSource::Existing) reused += ref.size;

    const auto recovered = reconstruct(oldVersion, plan);
    std::cout << "Reused from receiver:     " << reused << " bytes\n";
#endif
    const bool exact = recovered == newVersion;
    std::cout << "Receiver's existing file: " << oldVersion.size() << " bytes\n"
              << "Sender's updated file:    " << newVersion.size() << " bytes\n"
              << "Target chunk count:       " << count << "\n"
              << "Missing payload:          " << payloadSize << " bytes\n";
    if (!newVersion.empty()) {
        const double saved = 100.0 * (1.0 - static_cast<double>(payloadSize) /
                                                   static_cast<double>(newVersion.size()));
        std::cout << "Payload reduction:        " << std::fixed << std::setprecision(2)
                  << saved << "%\n";
    }
    std::cout << "Reconstruction matches:   " << (exact ? "YES" : "NO") << "\n";
    return exact;
}
} // namespace

int main(int argc, char** argv) {
    try {
        std::cout << "ZeroTrust | file synchronisation prototype\n"
                  << "Local simulation; no network or encryption.\n"
                  << "Payload counts exclude manifest and protocol overhead.\n\n";
        if (argc == 1) {
            auto oldVersion = fixture(8 * MiB);
            auto newVersion = oldVersion;
            newVersion.insert(newVersion.size() / 2, 1024, 'X');
            std::cout << "Demo: 1 KiB insertion into an 8 MiB binary file.\n";
            return run(oldVersion, newVersion) ? 0 : 1;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--large") {
            auto oldVersion = fixture(100 * MiB);
            auto newVersion = oldVersion;
            newVersion.replace(newVersion.size() / 2, 1024, 1024, 'X');
            std::cout << "Demo: replace 1 KiB in a 100 MiB binary file (NFR19 experiment).\n";
            return run(oldVersion, newVersion) ? 0 : 1;
        }
        if (argc == 3) {
            const auto oldVersion = loadFile(argv[1]);
            const auto newVersion = loadFile(argv[2]);
            return run(oldVersion, newVersion) ? 0 : 1;
        }
        std::cerr << "Usage: sync_demo [--large | OLD_FILE UPDATED_FILE]\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
