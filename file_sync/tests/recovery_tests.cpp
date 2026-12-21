#include "zerotrust/sync/recovery.hpp"

#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace zerotrust::sync;

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class F>
void expectFailure(F action) {
    try { action(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("Invalid operation succeeded");
}

std::string readFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    check(file.good(), "Expected file missing");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void testRecovery(const fs::path& dir) {
    const auto cacheDir = dir / "cache";
    const auto output = dir / "result";
    const std::string a(256 * 1024, 'A'), b(256 * 1024, 'B');
    const std::string c(256 * 1024, '\0');
    const auto data = a + b + a + c;
    const auto target = makeManifest(data);
    const auto requests = missingChunks(makeManifest(""), target);
    check(requests.size() == 3 && target.chunks.size() > 3, "Expected duplicate chunks");
    const auto& first = requests.front().info;
    const auto entry = cacheDir / hexDigest(first.hash);
    const auto get = [&](const MissingChunk& request) {
        return data.substr(request.offset, request.info.size);
    };
    {
        ChunkCache cache(cacheDir);
        expectFailure([&] { cache.store(first, "bad"); });
        check(!fs::exists(entry), "Invalid data stored");
        auto paused = resumeTransfer("", target, cache, output, get, 1);
        check(paused.received == 1 && paused.remaining == 2 && !fs::exists(output),
              "Interruption published output or ignored limit");
        check(cache.load(first) == get(requests.front()), "Bad stored chunk");
    }

    ChunkCache cache(cacheDir);
    check(cache.load(first) == get(requests.front()), "Cache did not persist");
    auto resumed = resumeTransfer("", target, cache, output, [&](const MissingChunk& request) {
        check(request.info.hash != first.hash, "Retransmitted verified chunk");
        return get(request);
    });
    check(resumed.cached == 1 && resumed.received == 2 && resumed.remaining == 0,
          "Wrong resume counts");
    check(readFile(output) == data, "Incorrect duplicate reconstruction");
    expectFailure([&] { resumeTransfer("", target, cache, output, get); });
    check(readFile(output) == data, "Destination overwritten");

    std::ofstream(entry, std::ios::binary) << "short";
    check(!cache.load(first), "Accepted truncated cache entry");
    fs::remove(entry);
    fs::create_directory(entry);
    check(!cache.load(first), "Accepted directory as chunk");
    fs::remove(entry);
    std::ofstream(entry, std::ios::binary) << std::string(first.size, 'X');
    check(!cache.load(first), "Accepted corrupt chunk of correct size");
    const auto repaired = dir / "repaired";
    const auto pending = resumeTransfer("", target, cache, repaired, get, 0);
    check(pending.remaining == 1 && pending.cached == 2 && !fs::exists(repaired),
          "Failed to skip damaged entry");
    expectFailure([&] {
        resumeTransfer("", target, cache, repaired, [](const MissingChunk& chunk) {
            return std::string(chunk.info.size, 'X');
        });
    });
    check(!fs::exists(repaired), "Corrupt transfer published");
    const auto fixed = resumeTransfer("", target, cache, repaired, get);
    check(fixed.received == 1 && fixed.cached == 2 && readFile(repaired) == data &&
          cache.load(first).has_value(), "Repair failed");

    const auto failed = dir / "bad-root";
    expectFailure([&] { publishVerified(failed, "xyz", makeManifest("abc")); });
    check(!fs::exists(failed), "Bad staged file published");
    const auto empty = dir / "empty";
    resumeTransfer(data, makeManifest(""), cache, empty, get);
    check(readFile(empty).empty(), "Empty output incorrect");

    const auto original = dir / "original";
    const auto updated = dir / "updated";
    publishVerified(original, a, makeManifest(a));
    publishVerified(updated, data, target);
    for (const auto& input : {original, updated})
        expectFailure([&] { resumeTransfer(a, target, cache, input, get); });
    const auto local = resumeTransfer(readFile(original), target, cache, dir / "copy", get, 0);
    check(local.local == 1 && local.cached == 2 && local.received == 0 &&
          readFile(original) == a && readFile(updated) == data &&
          readFile(dir / "copy") == data, "Local reuse or input preservation failed");
}
} // namespace

int main() {
    try {
        const auto dir = fs::temp_directory_path() /
            ("sync-test-" + std::to_string(std::random_device{}()));
        check(fs::create_directory(dir), "Test directory already exists");
        testRecovery(dir);
        fs::remove_all(dir);
        std::cout << "PASS persistent cache, resume, repair and publication\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
