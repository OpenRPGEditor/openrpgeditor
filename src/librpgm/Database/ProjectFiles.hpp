#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>

/**
 * A project's files, apart from its data: what version of RPG Maker it's for, its package.json, and laying out a new
 * project. The editor decides where a project goes and what it starts from; this does the files.
 */
namespace ProjectFiles {

struct ProjectVersion {
  // As the project file has it, such as "RPGMZ 1.8.0"
  std::string version;
  bool isMZ{false};
};

/**
 * The version on the first line of a project file, Game.rpgproject or Game.rmmzproject, if it's one the editor knows.
 */
[[nodiscard]] std::optional<ProjectVersion> readVersion(const std::filesystem::path& projectFile);

/**
 * Whether @p name can be a package.json name: lowercase, URL safe, not starting with '.' or '_', and at most 214
 * characters.
 */
[[nodiscard]] bool isValidPackageName(std::string_view name);
// A package.json name made from a game title: "My Game!" becomes "my-game"
[[nodiscard]] std::string packageNameFromTitle(std::string_view title);

/**
 * Keeps the project's package.json in step with its title: the window's title, and the name if it isn't a valid one,
 * as names written by older versions could be the game title as it was. Does nothing without a package.json.
 */
void updatePackage(const std::filesystem::path& projectDirectory, std::string_view gameTitle);

enum class InitialData : std::uint8_t {
  Basic,
  Tutorial,
  MapSet,
  HdLayout,
  Blank,
};

[[nodiscard]] bool validFolderName(std::string_view name);
// The example path is the selected installation's NewData (MV) or newdata
// (MZ). A blank project needs the installation folder but no template files.
[[nodiscard]] bool available(const std::filesystem::path& example, bool mz, InitialData data, bool allowMissing = false);
// Explicit setup selections take precedence over the installed runtime.
[[nodiscard]] std::string initialVersion(const std::filesystem::path& example, bool mz, int selected);

struct NewProject {
  std::filesystem::path directory;
  bool isMZ{false};
  // Written to the project file, such as "RPGMZ 1.8.0"
  std::string version;
  // For explicit starters, the selected installation’s example path. Blank never copies it.
  std::filesystem::path example;
  // Given to System.json and package.json, empty to keep the example's
  std::string gameTitle;
  bool extensionsEnabled{};
  // Unset retains the generic project-copy and folder-only APIs. The editor
  // requests an explicit template or an asset-free, editable starting map.
  std::optional<InitialData> initialData;
  std::string locale;
  // The host snapshots its live developer setting before starting the worker.
  // This only applies to Blank. Templates always need their source files.
  bool allowMissingEngines{};
};

/**
 * Makes a new project: its folders, its project file, and a copy of @p project.example if there is one. Returns the
 * project file, or nothing if the folder is there already.
 */
std::optional<std::filesystem::path> create(const NewProject& project, const std::stop_token& stop = {});

} // namespace ProjectFiles
