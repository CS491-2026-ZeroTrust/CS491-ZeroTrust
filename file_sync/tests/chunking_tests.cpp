#include "zerotrust/sync/chunking.hpp"

#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

using namespace zerotrust::sync;
namespace {

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

std::string fixture(std::size_t n) {
    std::mt19937 rng(491);
    std::string bytes(n, '\0');
    for (auto& c : bytes) c = static_cast<char>(rng() & 255);
    return bytes;
}

void checkRanges(std::string_view bytes, ChunkOptions options = {}) {
    auto ranges = chunkRanges(bytes, options);
    std::size_t offset = 0;
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        auto r = ranges[i];
        require(r.offset == offset && r.size > 0, "Chunks must be contiguous and nonempty");
        require(r.size <= options.maximum, "Chunk exceeds maximum");
        if (i + 1 != ranges.size())
            require(r.size >= options.minimum, "Non-final chunk below minimum");
        offset += r.size;
    }
    require(offset == bytes.size(), "Chunks must cover the entire file");
}

void checkRoundTrip(std::string_view oldBytes, std::string_view newBytes) {
    auto plan = planTransfer(oldBytes, newBytes);
    require(reconstruct(oldBytes, plan) == newBytes, "Reconstruction did not match");
    require(plan.payload.size() <= newBytes.size(), "Payload exceeds target size");
}

template<class F>
void expectInvalid(F f) {
    try { f(); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid input was accepted");
}

} // namespace

int main() {
    try {
        const auto data = fixture(8 * 1024 * 1024);
        checkRanges("");
        checkRanges("abc");
        checkRanges(data);
        checkRanges(std::string(1000000, '\0'));
        std::cout << "PASS empty, short, random and repetitive chunk boundaries\n";

        checkRoundTrip("", "");
        checkRoundTrip(data, "");
        checkRoundTrip("", data);
        checkRoundTrip("old", std::string("a\0b", 3));
        std::cout << "PASS empty, new, deleted and binary file reconstruction\n";

        const auto identical = planTransfer(data, data);
        require(identical.payload.empty(), "Identical version should need no payload");
        require(reconstruct(data, identical) == data, "Identical reconstruction failed");
        std::cout << "PASS unchanged file sends zero payload\n";

        auto inserted = data;
        inserted.insert(inserted.size() / 2, 1024, 'X');
        auto plan = planTransfer(data, inserted);
        require(reconstruct(data, plan) == inserted, "Insertion reconstruction failed");
        require(plan.payload.size() < 1024 * 1024, "Insertion did not reuse enough chunks");
        std::cout << "PASS insertion, payload " << plan.payload.size() << " bytes\n";

        auto edited = data;
        edited.replace(edited.size() / 2, 1024, 1024, 'Y');
        auto editPlan = planTransfer(data, edited);
        require(reconstruct(data, editPlan) == edited, "Edit reconstruction failed");
        require(editPlan.payload.size() < 1024 * 1024, "Edit did not reuse enough chunks");
        edited.erase(edited.size() / 2, 4096);
        checkRoundTrip(data, edited);
        std::cout << "PASS replacement and deletion within file\n";

        const std::string repeat(512, 'R');
        const auto duplicated = planTransfer("", repeat, {64, 64, 64});
        require(duplicated.payload.size() == 64, "Duplicate chunks should be included once");
        require(reconstruct("", duplicated) == repeat, "Duplicate reconstruction failed");
        std::cout << "PASS repeated missing chunks sent only once\n";

        expectInvalid([] { chunkRanges("abc", {32, 64, 128}); });
        expectInvalid([] { chunkRanges("abc", {64, 96, 128}); });
        expectInvalid([] { reconstruct("abc", {3, {{ChunkSource::Existing, 2, 3}}, ""}); });
        expectInvalid([] { reconstruct("", {2, {{ChunkSource::Payload, 0, 1}}, "a"}); });
        expectInvalid([] { reconstruct("abc", {0, {{ChunkSource::Existing, 0, 0}}, ""}); });
        std::cout << "PASS invalid options and malformed plans rejected\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
