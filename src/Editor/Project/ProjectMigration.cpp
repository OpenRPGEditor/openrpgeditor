#include "Editor/Project/ProjectMigration.hpp"
#include "Editor/Project/ProjectExtensions.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <SDL3/SDL_stdinc.h>
#include <vector>

namespace editor {
namespace {
namespace fs = std::filesystem;
using File = fs::path;

struct Entry {
  fs::file_type type;
  fs::file_time_type modified{};
  uintmax_t size{};
  uint64_t fingerprint{14695981039346656037ULL};
  bool operator==(const Entry&) const = default;
};

using Inventory = std::map<File, Entry>;

bool inventory(const File& directory, Inventory& entries) {
  std::error_code ec;
  fs::recursive_directory_iterator item(directory, ec);
  while (!ec && item != fs::recursive_directory_iterator{}) {
    const auto status = item->symlink_status(ec);
    if (ec || (!fs::is_regular_file(status) && !fs::is_directory(status))) {
      return false;
    }

    Entry entry{status.type()};
    entry.modified = item->last_write_time(ec);
    if (!ec && fs::is_regular_file(status)) {
      entry.size = item->file_size(ec);
    }

    if (ec) {
      return false;
    }

    // A tool may preserve both length and timestamp when rewriting a file.
    if (fs::is_regular_file(status)) {
      std::ifstream input(item->path(), std::ios::binary);
      std::array<char, 16384> bytes;
      while (input) {
        input.read(bytes.data(), bytes.size());
        for (std::streamsize i = 0; i < input.gcount(); ++i) {
          entry.fingerprint = (entry.fingerprint ^ static_cast<unsigned char>(bytes[i])) * 1099511628211ULL;
        }
      }

      if (!input.eof() || input.bad()) {
        return false;
      }
    }

    entries.emplace(item->path().lexically_relative(directory), entry);
    item.increment(ec);
  }

  return !ec;
}

bool sameBytes(const File& a, const File& b) {
  std::ifstream first(a, std::ios::binary);
  std::ifstream second(b, std::ios::binary);
  if (!first || !second) {
    return false;
  }

  std::array<char, 16384> left{}, right{};
  do {
    first.read(left.data(), left.size());
    second.read(right.data(), right.size());
    if (first.gcount() != second.gcount() || !std::equal(left.begin(), left.begin() + first.gcount(), right.begin())) {
      return false;
    }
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
    if (!absent(to)) {
      return false;
    }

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
    if (i > 1) {
      name += "." + std::to_string(i);
    }

    if (!current.contains(name) && !oldFiles.contains(name)) {
      return name;
    }
  }
}

bool safeText(std::string_view value) {
  const char* position = value.data();
  auto remaining = value.size();
  int lines = 0;
  while (remaining) {
    auto start = position;
    const auto c = SDL_StepUTF8(&position, &remaining);
    if ((c == SDL_INVALID_UNICODE_CODEPOINT && position - start == 1) || (c < 32 && c != '\t' && c != '\n' && c != '\r')) {
      return false;
    }

    if (c == '\n' && ++lines > 24000) {
      return false;
    }
  }

  return true;
}

bool readText(const File& path, uintmax_t size, std::string& text) {
  text.resize(size);
  std::ifstream in(path, std::ios::binary);
  return in.read(text.data(), text.size()) && safeText(text);
}

SettingsConflict compare(const File& file, const File& current, const File& previous, const Entry& left, const Entry& right, size_t& budget) {
  SettingsConflict conflict{.relative = file};
  conflict.currentFolder = left.type == fs::file_type::directory;
  conflict.previousFolder = right.type == fs::file_type::directory;
  if (conflict.currentFolder || conflict.previousFolder) {
    conflict.comparison = Comparison::Directory;
  } else if (left.size <= 1024 * 1024 && right.size <= 1024 * 1024 && left.size + right.size <= budget) {
    std::string a, b;
    if (readText(current / file, left.size, a) && readText(previous / file, right.size, b)) {
      budget -= left.size + right.size;
      conflict.comparison = Comparison::Text;
      conflict.current = std::move(a);
      conflict.previous = std::move(b);
    }
  }

  return conflict;
}

struct Transfer {
  File file;
  bool duplicate{};
  bool collision{};
};

// Temporarily park displaced files until the whole move succeeds. On rollback
// failure never discard a directory that might contain the only remaining copy.
class Staging {
public:
  explicit Staging(const File& root)
  : m_path(root / (".ore-merge-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {}

  ~Staging() {
    if (m_created && !m_preserve) {
      std::error_code ec;
      fs::remove_all(m_path, ec);
    }
  }

  File reserve() {
    if (!m_created) {
      std::error_code ec;
      if (!fs::create_directory(m_path, ec)) {
        return {};
      }

      m_created = true;
    }

    return m_path / std::to_string(++m_count);
  }

  bool apply(const std::vector<Move>& moves) {
    for (size_t index = 0; index < moves.size(); ++index) {
      if (moves[index].apply()) {
        continue;
      }

      while (index > 0) {
        const auto& move = moves[--index];
        if (!Move{move.to, move.from}.apply()) {
          m_preserve = true;
        }
      }

      return false;
    }

    return true;
  }

private:
  File m_path;
  size_t m_count{};
  bool m_created{};
  bool m_preserve{};
};
} // namespace

bool SettingsConflict::validCombination(std::string_view combined) const {
  if (comparison != Comparison::Text || combined.size() > current.size() + previous.size() || !safeText(combined)) {
    return false;
  }

  auto extension = relative.extension().string();
  std::ranges::transform(extension, extension.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });

  return extension != ".json" || nlohmann::json::accept(combined);
}

MigrationResult mergeProjectSettings(const File& root, const ResolveConflicts& resolve) {
  using enum MigrationResult;
  if (!hasLegacyProjectSettings(root)) {
    return Completed;
  }

  const File previous = root / "editor";
  const File current = root / "oreconfig";
  Inventory oldFiles, newFiles;
  if (!inventory(previous, oldFiles)) {
    return Failed;
  }

  if (!projectExtensionsEnabled(root)) {
    return enableProjectExtensions(root) ? Completed : Failed;
  }

  if (!inventory(current, newFiles)) {
    return Failed;
  }

  std::vector<Transfer> transfers;
  std::vector<File> emptyDirectories{previous};
  std::vector<SettingsConflict> conflicts;
  size_t budget = 32 * 1024 * 1024;
  File moved;
  for (const auto& [file, entry] : oldFiles) {
    if (!moved.empty() && std::mismatch(moved.begin(), moved.end(), file.begin(), file.end()).first == moved.end()) {
      continue;
    }

    moved.clear();
    const bool folder = entry.type == fs::file_type::directory;
    const auto match = newFiles.find(file);
    if (match != newFiles.end()) {
      if (folder && match->second.type == fs::file_type::directory) {
        emptyDirectories.push_back(previous / file);
        continue;
      }

      if (!folder && match->second.type == fs::file_type::regular && entry.size == match->second.size && sameBytes(previous / file, current / file)) {
        transfers.push_back({file, true, false});
        continue;
      }

      conflicts.push_back(compare(file, current, previous, match->second, entry, budget));
    }

    transfers.push_back({file, false, match != newFiles.end()});
    if (folder) {
      moved = file;
    }
  }

  std::vector<SettingsDecision> decisions(conflicts.size());
  if (!conflicts.empty() && (!resolve || !resolve(conflicts, decisions))) {
    return Cancelled;
  }

  for (size_t i = 0; i < decisions.size(); ++i) {
    if (decisions[i].choice == SettingsChoice::Cancel) {
      return Cancelled;
    }

    if (decisions[i].choice == SettingsChoice::Combine && !conflicts[i].validCombination(decisions[i].combined)) {
      return Failed;
    }
  }

  Staging stage(root);
  std::vector<Move> moves;
  size_t index = 0;
  for (const auto& [file, duplicate, collision] : transfers) {
    if (duplicate) {
      const auto temporary = stage.reserve();
      if (temporary.empty()) {
        return Failed;
      }

      moves.push_back({previous / file, temporary});
      continue;
    }

    if (!collision) {
      moves.push_back({previous / file, current / file});
      continue;
    }

    const auto& decision = decisions[index++];
    const auto displace = [&](const File& directory, const char* suffix) {
      const auto target = decision.backup ? current / backup(file, suffix, oldFiles, newFiles) : stage.reserve();
      if (target.empty()) {
        return false;
      }

      moves.push_back({directory / file, target});
      return true;
    };

    if (decision.choice != SettingsChoice::UseCurrent && !displace(current, ".oreconfig.bak")) {
      return Failed;
    }

    if (decision.choice == SettingsChoice::UsePrevious) {
      moves.push_back({previous / file, current / file});
    } else if (!displace(previous, ".editor.bak")) {
      return Failed;
    }

    if (decision.choice == SettingsChoice::Combine) {
      const auto temporary = stage.reserve();
      if (temporary.empty()) {
        return Failed;
      }

      std::ofstream output(temporary, std::ios::binary);
      output << decision.combined;
      output.close();
      if (!output) {
        return Failed;
      }

      moves.push_back({temporary, current / file});
    }
  }

  Inventory check;
  if (!hasLegacyProjectSettings(root) || !projectExtensionsEnabled(root) || !inventory(previous, check) || check != oldFiles) {
    return Failed;
  }

  check.clear();
  if (!inventory(current, check) || check != newFiles || !stage.apply(moves)) {
    return Failed;
  }

  std::error_code ec;
  for (auto it = emptyDirectories.rbegin(); it != emptyDirectories.rend(); ++it) {
    if (!fs::remove(*it, ec)) {
      return Failed;
    }
  }

  return Completed;
}

MigrationResult migrateProjectSettings(const File& root, const ResolveSettings& resolve) {
  return mergeProjectSettings(root, [&](auto conflicts, auto decisions) {
    if (!resolve) {
      return false;
    }

    for (size_t i = 0; i < conflicts.size(); ++i) {
      decisions[i].choice = resolve(conflicts[i].relative);
      if (decisions[i].choice == SettingsChoice::Cancel) {
        return false;
      }
    }

    return true;
  });
}
} // namespace editor
