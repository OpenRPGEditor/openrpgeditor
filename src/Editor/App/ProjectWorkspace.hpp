#pragma once
#include "glacier/core/Settings.hpp"
#include <filesystem>

namespace editor {
// Snapshot the format for background writers without retaining editor state.
void configureJsonFormat(const glacier::Settings& global, const std::filesystem::path& root = {}, const glacier::Settings::Json& project = {});

// Database::load binds the transient store to the new project. Save the prior
// workspace before replacing the database, restore after the new load.
[[nodiscard]] glacier::Settings loadWorkspace(const std::filesystem::path& root, const glacier::Settings& global);
[[nodiscard]] int workspaceZoomStep(const glacier::Settings& settings);
[[nodiscard]] bool saveWorkspace(const std::filesystem::path& root, glacier::Settings& global, const glacier::Settings& state);
} // namespace editor
