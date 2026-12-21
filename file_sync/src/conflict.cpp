#include "zerotrust/sync/conflict.hpp"
#include "zerotrust/sync/recovery.hpp"

#include <stdexcept>

namespace zerotrust::sync {
namespace fs = std::filesystem;

namespace {
bool same(const FileManifest& a, const FileManifest& b) {
    return a.fileSize == b.fileSize && a.root == b.root;
}

std::optional<FileManifest> snapshot(const std::optional<std::string>& bytes) {
    if (!bytes) return std::nullopt;
    return makeManifest(*bytes);
}
} // namespace

Change compareVersions(const FileManifest& base,
                       const std::optional<FileManifest>& left,
                       const std::optional<FileManifest>& right) {
    validateManifest(base);
    if (left) validateManifest(*left);
    if (right) validateManifest(*right);

    const bool leftUnchanged = left && same(base, *left);
    const bool rightUnchanged = right && same(base, *right);
    if (leftUnchanged && rightUnchanged) return Change::Unchanged;
    if (leftUnchanged) return Change::RightOnly;
    if (rightUnchanged) return Change::LeftOnly;
    if (!left && !right) return Change::BothDeleted;
    if (!left || !right) return Change::DeleteVsEdit;
    return same(*left, *right) ? Change::Identical : Change::DifferentEdits;
}

Change checkAndPreserve(const std::string& base,
                        const std::optional<std::string>& left,
                        const std::optional<std::string>& right,
                        const fs::path& directory) {
    const auto shared = makeManifest(base);
    const auto a = snapshot(left);
    const auto b = snapshot(right);
    const auto result = compareVersions(shared, a, b);
    if (result != Change::DifferentEdits && result != Change::DeleteVsEdit)
        return result;

    if (!fs::create_directory(directory))
        throw std::runtime_error("Refusing to reuse conflict directory: " + directory.string());

    publishVerified(directory / "base.bin", base, shared);
    if (a) publishVerified(directory / "left.bin", *left, *a);
    if (b) publishVerified(directory / "right.bin", *right, *b);
    if (result == Change::DeleteVsEdit) {
        const std::string side = a ? "right" : "left";
        const auto marker = side + " deleted the shared version\nBase Merkle root: " +
                            hexDigest(shared.root) + "\n";
        publishVerified(directory / (side + ".deleted.txt"), marker, makeManifest(marker));
    }
    return result;
}

} // namespace zerotrust::sync
