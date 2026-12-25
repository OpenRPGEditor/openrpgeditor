#pragma once

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
enum class SettingsChoice {
  Cancel,
  UseCurrent,
  UsePrevious,
  Combine
};

enum class MigrationResult {
  Completed,
  Cancelled,
  Failed
};

enum class Comparison {
  Text,
  WholeFiles,
  Directory
};

struct SettingsConflict {
  std::filesystem::path relative;
  Comparison comparison{Comparison::WholeFiles};
  bool currentFolder{};
  bool previousFolder{};
  std::string current;
  std::string previous;
  [[nodiscard]] bool validCombination(std::string_view combined) const;
};

struct SettingsDecision {
  SettingsChoice choice{SettingsChoice::Cancel};
  bool backup{true};
  std::string combined;
};

// The resolver can choose contents but never supplies destination paths.
using ResolveConflicts = std::function<bool(std::span<const SettingsConflict>, std::span<SettingsDecision>)>;
[[nodiscard]] MigrationResult mergeProjectSettings(const std::filesystem::path& root, const ResolveConflicts& resolve);

// The callback receives the path relative to the editor and oreconfig
// directories. All choices are collected before moving the first file.
using ResolveSettings = std::function<SettingsChoice(const std::filesystem::path&)>;
[[nodiscard]] MigrationResult migrateProjectSettings(const std::filesystem::path& root, const ResolveSettings& resolve);
} // namespace editor
