#include "Editor/Project/ProjectMigration.hpp"
#include "Editor/Project/ProjectExtensions.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <vector>

namespace editor {
namespace {
namespace fs = std::filesystem;
using File = fs::path;

struct Entry {
  fs::file_type type;
  fs::file_time_type modified{};
  uintmax_t size{};
  bool operator==(const Entry&) const = default;
};

using Inventory = std::map<File, Entry>;

bool inventory(const File& directory, Inventory& entries) {
  std::error_code ec;
  fs::recursive_directory_iterator item(directory, ec);
  while (!ec && item != fs::recursive_directory_iterator{}) {
    const auto status = item->symlink_status(ec);
    if (ec || (!fs::is_regular_file(status) && !fs::is_directory(status)))
      return false;
    Entry entry{status.type()};
    entry.modified = item->last_write_time(ec);
    if (!ec && fs::is_regular_file(status))
      entry.size = item->file_size(ec);
    if (ec)
      return false;
    entries.emplace(item->path().lexically_relative(directory), entry);
    item.increment(ec);
  }
  return !ec;
}

bool sameBytes(const File& a, const File& b) {
  std::ifstream first(a, std::ios::binary);
  std::ifstream second(b, std::ios::binary);
  if (!first || !second)
    return false;
  std::array<char, 16384> left{}, right{};
  do {
    first.read(left.data(), left.size());
    second.read(right.data(), right.size());
    if (first.gcount() != second.gcount() || !std::equal(left.begin(), left.begin() + first.gcount(), right.begin()))
      return false;
  } while (first && second);
  return first.eof() && second.eof() && !first.bad() && !second.bad();
}

bool absent(const File& path) {
  std::error_code ec;
  return fs::symlink_status(path, ec).type() == fs::file_type::not_found;
}

struct Move {
  File from;
  File to;
  bool apply() const {
    if (!absent(to))
      return false;
    std::error_code ec;
    fs::rename(from, to, ec);
    return !ec;
  }
};

// Backups sit next to the selected file. Never shadow a file that is still
// waiting to move from the old directory or one from an earlier migration.
File backup(const File& file, const char* suffix, const Inventory& oldFiles, const Inventory& current) {
  for (int i = 1;; ++i) {
    auto name = file;
    name += suffix;
    if (i > 1)
      name += "." + std::to_string(i);
    if (!current.contains(name) && !oldFiles.contains(name))
      return name;
  }
}
} // namespace

MigrationResult migrateProjectSettings(const File& root, const ResolveSettings& resolve) {
  using enum MigrationResult;
  if (!hasLegacyProjectSettings(root))
    return Completed;
  if (!projectExtensionsEnabled(root))
    return enableProjectExtensions(root) ? Completed : Failed;

  const File previous = root / "editor";
  const File current = root / "oreconfig";
  Inventory oldFiles, newFiles;
  if (!inventory(previous, oldFiles) || !inventory(current, newFiles))
    return Failed;
  std::vector<Move> moves;
  std::vector<File> emptyDirectories{previous};
  std::vector<File> duplicates;
  // A moved directory includes its complete subtree.
  File moved;
  for (const auto& [file, entry] : oldFiles) {
    if (!moved.empty() && std::mismatch(moved.begin(), moved.end(), file.begin(), file.end()).first == moved.end())
      continue;
    moved.clear();
    const bool folder = entry.type == fs::file_type::directory;
    const auto match = newFiles.find(file);
    if (match != newFiles.end()) {
      if (folder && match->second.type == fs::file_type::directory) {
        emptyDirectories.push_back(previous / file);
        continue;
      }
      if (!folder && match->second.type == fs::file_type::regular && entry.size == match->second.size && sameBytes(previous / file, current / file)) {
        duplicates.push_back(file);
        continue;
      }
      const auto choice = resolve ? resolve(file) : SettingsChoice::Cancel;
      if (choice == SettingsChoice::Cancel)
        return Cancelled;
      if (choice == SettingsChoice::UsePrevious)
        moves.push_back({current / file, current / backup(file, ".oreconfig.bak", oldFiles, newFiles)});
      else {
        moves.push_back({previous / file, current / backup(file, ".editor.bak", oldFiles, newFiles)});
        if (folder)
          moved = file;
        continue;
      }
    }
    moves.push_back({previous / file, current / file});
    if (folder)
      moved = file;
  }

  Inventory check;
  if (!hasLegacyProjectSettings(root) || !projectExtensionsEnabled(root) || !inventory(previous, check) || check != oldFiles)
    return Failed;
  check.clear();
  if (!inventory(current, check) || check != newFiles)
    return Failed;

  for (size_t index = 0; index < moves.size(); ++index) {
    if (moves[index].apply())
      continue;
    // Even if another writer prevents rollback, both versions remain.
    while (index > 0) {
      const auto& move = moves[--index];
      Move{move.to, move.from}.apply();
    }
    return Failed;
  }
  std::error_code ec;
  for (const auto& file : duplicates)
    if (!sameBytes(previous / file, current / file) || !fs::remove(previous / file, ec))
      return Failed;
  for (auto it = emptyDirectories.rbegin(); it != emptyDirectories.rend(); ++it)
    if (!fs::remove(*it, ec))
      return Failed;
  return Completed;
}
} // namespace editor
