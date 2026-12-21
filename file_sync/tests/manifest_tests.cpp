#include "zerotrust/sync/manifest.hpp"

#include <iostream>
#include <stdexcept>

using namespace zerotrust::sync;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class F>
void expectInvalid(F action) {
    try { action(); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Accepted invalid manifest or transfer");
}
} // namespace

int main() {
    try {
        const auto empty = makeManifest("");
        require(empty.chunks.empty() && empty.fileSize == 0 &&
                hexDigest(empty.root) ==
                "dbc1b4c900ffe48d575b5da5c638040125f65db0fe3e24494b76ea986457d986",
                "Empty tree mismatch");
        require(reconstructVerified("", empty, empty, "").empty(), "Empty transfer");
        const auto abc = makeManifest("abc");
        require(hexDigest(abc.chunks.at(0).hash) ==
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                "SHA-256 test vector mismatch");
        require(reconstructVerified("abc", abc, empty, "").empty(), "Delete all bytes");

        const ChunkOptions fixed{64, 64, 64};
        const std::string a(64, 'A'), b(64, 'B'), c(64, 'C');
        const auto original = makeManifest(a + b + c, fixed);
        require(hexDigest(original.root) ==
                "7906fe0c599cc27c123d9dc4e55692334df6e6eb167ca2923d2aca7bb5201001",
                "Three-leaf tree mismatch");
        require(missingChunks(original, original).empty(), "Identical file sent data");
        require(reconstructVerified(a+b+c, original, original, "", fixed) == a+b+c,
                "Identical reconstruction");

        const std::string binary(64, '\0');
        const auto updated = makeManifest(c + binary + a + binary, fixed);
        const auto missing = missingChunks(original, updated);
        require(missing.size() == 1 && missing.front().offset == 64 &&
                verifyChunk(binary, missing.front().info), "Incorrect unique request");
        require(reconstructVerified(a+b+c, original, updated, binary, fixed)
                == c + binary + a + binary, "Modified/repeated reconstruction");
        expectInvalid([&] { reconstructVerified(a+b+c, original, updated, b, fixed); });
        expectInvalid([&] { reconstructVerified(a+b+c, original, updated, binary.substr(1), fixed); });
        expectInvalid([&] { reconstructVerified(a+b+c, original, updated, binary+"x", fixed); });
        // Stale local bytes must fail even with an intact payload.
        expectInvalid([&] { reconstructVerified(b+b+c, original, updated, binary, fixed); });
        expectInvalid([&] { reconstructVerified("", empty, original, b+a+c, fixed); });

        auto bad = original;
        bad.root[0] ^= 1;
        expectInvalid([&] { missingChunks(empty, bad); });
        bad = original;
        ++bad.fileSize;
        expectInvalid([&] { missingChunks(bad, empty); });
        bad = original;
        bad.chunks[0].hash[0] ^= 1;
        expectInvalid([&] { missingChunks(empty, bad); });
        bad = abc;
        bad.fileSize = bad.chunks[0].size = 0;
        bad.root = merkleRoot(bad.chunks);
        expectInvalid([&] { missingChunks(empty, bad); });
        bad.fileSize = bad.chunks[0].size = 4;
        bad.root = merkleRoot(bad.chunks);
        expectInvalid([&] { missingChunks(abc, bad); });

        std::cout << "PASS SHA-256, Merkle trees, reuse, verification and invalid inputs\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
