#pragma once

#include "zerotrust/sync/manifest.hpp"

#include <filesystem>
#include <optional>

namespace zerotrust::sync {

enum class Change {
    Unchanged, LeftOnly, RightOnly, Identical, BothDeleted,
    DifferentEdits, DeleteVsEdit
};

// All present versions must use the same chunking options. A missing
// optional means confirmed deletion, never an unsuccessful file read.
Change compareVersions(const FileManifest& base,
                       const std::optional<FileManifest>& left,
                       const std::optional<FileManifest>& right);

// Compare local snapshots with default chunking. Only conflicts create
// a new directory. Existing files and directories are never replaced.
Change checkAndPreserve(const std::string& base,
                        const std::optional<std::string>& left,
                        const std::optional<std::string>& right,
                        const std::filesystem::path& directory);

} // namespace zerotrust::sync
