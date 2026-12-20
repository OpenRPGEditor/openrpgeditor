#pragma once

#include <filesystem>
#include <functional>

namespace editor {
enum class SettingsChoice { Cancel, UseCurrent, UsePrevious };
enum class MigrationResult { Completed, Cancelled, Failed };

// The callback receives the path relative to the editor and oreconfig
// directories. All choices are collected before moving the first file.
using ResolveSettings = std::function<SettingsChoice(const std::filesystem::path&)>;
[[nodiscard]] MigrationResult migrateProjectSettings(const std::filesystem::path& root, const ResolveSettings& resolve);
} // namespace editor
