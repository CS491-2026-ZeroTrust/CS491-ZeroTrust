#include "zerotrust/sync/conflict.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace zerotrust::sync;

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    check(in.good(), "Missing preserved file");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void run(const fs::path& root) {
    const std::string base("A\0B", 3), left("A\0L", 3), right("R\0B", 3);
    const auto unused = root / "unused";
    check(checkAndPreserve(base, base, base, unused) == Change::Unchanged, "Unchanged");
    check(checkAndPreserve(base, left, base, unused) == Change::LeftOnly, "Left edit");
    check(checkAndPreserve(base, base, right, unused) == Change::RightOnly, "Right edit");
    check(checkAndPreserve(base, left, left, unused) == Change::Identical, "Identical edits");
    check(checkAndPreserve(base, std::nullopt, base, unused) == Change::LeftOnly, "Left deletion");
    check(checkAndPreserve(base, base, std::nullopt, unused) == Change::RightOnly, "Right deletion");
    check(checkAndPreserve(base, std::nullopt, std::nullopt, unused) == Change::BothDeleted,
          "Both deleted");
    check(!fs::exists(unused), "Created spurious conflict files");

    const auto edits = root / "edits";
    check(checkAndPreserve(base, left, right, edits) == Change::DifferentEdits,
          "Missed different same-size edits");
    check(read(edits / "base.bin") == base && read(edits / "left.bin") == left &&
          read(edits / "right.bin") == right, "Wrong preserved content");
    bool refused = false;
    try { checkAndPreserve(base, right, left, edits); }
    catch (const std::runtime_error&) { refused = true; }
    check(refused && read(edits / "left.bin") == left && read(edits / "right.bin") == right,
          "Overwrote previous conflict");

    const auto deleted = root / "left-deletion";
    check(checkAndPreserve(base, std::nullopt, right, deleted) == Change::DeleteVsEdit,
          "Missed left deletion conflict");
    check(read(deleted / "right.bin") == right && read(deleted / "base.bin") == base &&
          !fs::exists(deleted / "left.bin") &&
          read(deleted / "left.deleted.txt").find(hexDigest(makeManifest(base).root)) != std::string::npos,
          "Deletion or modified version lost");

    const auto empty = root / "right-deletion";
    check(checkAndPreserve(base, std::string{}, std::nullopt, empty) == Change::DeleteVsEdit,
          "Confused empty file with deletion");
    check(read(empty / "left.bin").empty() && !read(empty / "right.deleted.txt").empty() &&
          read(empty / "base.bin") == base, "Empty modified file lost");

    auto corrupt = makeManifest(left);
    corrupt.root[0] ^= 1;
    bool rejected = false;
    try { compareVersions(makeManifest(base), corrupt, makeManifest(right)); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "Compared invalid manifest");
}
} // namespace

int main() {
    try {
        const auto dir = fs::temp_directory_path() /
            ("conflict-test-" + std::to_string(std::random_device{}()));
        check(fs::create_directory(dir), "Test directory already exists");
        run(dir);
        fs::remove_all(dir);
        std::cout << "PASS three-way comparison and verified conflict preservation\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
