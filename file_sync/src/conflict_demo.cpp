#include "zerotrust/sync/conflict.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace zerotrust::sync;

namespace {
std::string readFile(const fs::path& path) {
    if (!fs::is_regular_file(path))
        throw std::runtime_error("Expected a regular input file: " + path.string());
    const auto size = fs::file_size(path);
    if (size > 128 * 1024 * 1024)
        throw std::runtime_error("Demo supports inputs up to 128 MiB each");
    std::ifstream in(path, std::ios::binary);
    std::string bytes(size, '\0');
    if (!in.read(bytes.data(), bytes.size()) || in.peek() != std::char_traits<char>::eof() || in.bad())
        throw std::runtime_error("Cannot read stable input: " + path.string());
    return bytes;
}

std::optional<std::string> readSide(const std::string& argument) {
    if (argument == "--deleted") return std::nullopt;
    return readFile(argument);
}

void show(const std::string& base, const std::optional<std::string>& left,
          const std::optional<std::string>& right, const fs::path& output) {
    const auto decision = checkAndPreserve(base, left, right, output);
    switch (decision) {
    case Change::Unchanged: std::cout << "Unchanged on both sides\n"; return;
    case Change::LeftOnly: std::cout << (left ? "Left edit only\n" : "Left deletion only\n"); return;
    case Change::RightOnly: std::cout << (right ? "Right edit only\n" : "Right deletion only\n"); return;
    case Change::Identical: std::cout << "Identical edits on both sides\n"; return;
    case Change::BothDeleted: std::cout << "Deleted on both sides\n"; return;
    case Change::DifferentEdits: std::cout << "CONFLICT: different edits\n"; break;
    case Change::DeleteVsEdit: std::cout << "CONFLICT: deletion versus edit\n"; break;
    }
    std::cout << "Verified copies in " << output << "\n"
              << "  base.bin\n  " << (left ? "left.bin" : "left.deleted.txt")
              << "\n  " << (right ? "right.bin" : "right.deleted.txt") << "\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        std::cout << "ZeroTrust | local three-way comparison (no network)\n";
        if (argc == 2) {
            const fs::path root(argv[1]);
            fs::create_directories(root);
            const std::string base = "Meeting at 10:00\n";
            const std::string left = "Meeting at 11:00\n";
            const std::string right = "Meeting at 12:00\n";
            show(base, base, base, root / "unchanged");
            show(base, left, base, root / "one-edit");
            show(base, left, left, root / "identical");
            show(base, left, right, root / "different-edits");
            show(base, std::nullopt, right, root / "delete-edit");
        } else if (argc == 5) {
            show(readFile(argv[1]), readSide(argv[2]), readSide(argv[3]), argv[4]);
        } else {
            std::cerr << "Usage: conflict_demo OUTPUT_DIR\n"
                      << "   or: conflict_demo BASE LEFT RIGHT NEW_CONFLICT_DIR\n"
                      << "Use --deleted for a deleted LEFT or RIGHT.\n";
            return 2;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Comparison or preservation failed: " << error.what() << '\n';
        return 1;
    }
}
