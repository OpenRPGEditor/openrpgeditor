#include "Database/ProjectFiles.hpp"

#include "Database/Versions.hpp"
#include "Utils/Log.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <fstream>

namespace ProjectFiles {
namespace {
constexpr auto DefaultPackageName = "untitled-game"sv;
constexpr size_t MaxPackageNameLength = 214;

constexpr bool isPackageNameCharacter(const char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~'; }

std::string trimmed(const std::string& text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// Reads a JSON file, changes it, and writes it back, keeping the order of its keys
template <typename Apply>
void editJson(const std::filesystem::path& path, const Apply& apply) {
  if (!exists(path)) {
    return;
  }
  nlohmann::ordered_json json;
  if (std::ifstream file(path); file.good()) {
    json = nlohmann::ordered_json::parse(file, nullptr, false);
  }
  if (json.is_object()) {
    apply(json);
    if (std::ofstream file(path); file.good()) {
      file << json.dump(4);
    }
  }
}
} // namespace

std::optional<ProjectVersion> readVersion(const std::filesystem::path& projectFile) {
  std::ifstream file(projectFile);
  std::string line;
  std::getline(file, line);
  ProjectVersion result{.version = trimmed(line)};
  if (std::ranges::find(KnownRPGMVVersions, result.version) != KnownRPGMVVersions.end()) {
    return result;
  }
  if (std::ranges::find(KnownRPGMZVersions, result.version) != KnownRPGMZVersions.end()) {
    result.isMZ = true;
    return result;
  }
  return std::nullopt;
}

bool isValidPackageName(const std::string_view name) {
  return !name.empty() && name.size() <= MaxPackageNameLength && name.front() != '.' && name.front() != '_' && std::ranges::all_of(name, isPackageNameCharacter);
}

std::string packageNameFromTitle(const std::string_view title) {
  std::string name;
  for (const char c : title) {
    if (const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; isPackageNameCharacter(lower)) {
      name += lower;
    } else if (!name.empty() && name.back() != '-') {
      name += '-';
    }
  }
  while (!name.empty() && (name.front() == '.' || name.front() == '_' || name.front() == '-')) {
    name.erase(name.begin());
  }
  if (name.size() > MaxPackageNameLength) {
    name.resize(MaxPackageNameLength);
  }
  while (!name.empty() && name.back() == '-') {
    name.pop_back();
  }
  return name.empty() ? std::string(DefaultPackageName) : name;
}

void updatePackage(const std::filesystem::path& projectDirectory, const std::string_view gameTitle) {
  editJson(projectDirectory / "package.json", [gameTitle](nlohmann::ordered_json& package) {
    if (!package.contains("name") || !package["name"].is_string() || !isValidPackageName(package["name"].get<std::string>())) {
      package["name"] = packageNameFromTitle(gameTitle);
    }
    if (package.contains("window") && package["window"].is_object()) {
      package["window"]["title"] = gameTitle;
    }
  });
}

std::optional<std::filesystem::path> create(const NewProject& project) {
  static constexpr std::array<std::string_view, 24> directories{{
      "data"sv,           "editor"sv,      "fonts"sv,      "audio/bgm"sv,      "audio/bgs"sv,    "audio/me"sv,      "audio/se"sv,       "img/animations"sv, "img/battlebacks1"sv, "img/battlebacks2"sv,
      "img/characters"sv, "img/enemies"sv, "img/faces"sv,  "img/parallaxes"sv, "img/pictures"sv, "img/sv_actors"sv, "img/sv_enemies"sv, "img/system"sv,     "img/tilesets"sv,     "img/titles1"sv,
      "img/titles2"sv,    "js/libs"sv,     "js/plugins"sv, "movies"sv,
  }};

  if (!create_directories(project.directory)) {
    return std::nullopt;
  }
  for (const auto& directory : directories) {
    create_directories(project.directory / directory);
  }

  const auto projectFile = project.directory / (project.isMZ ? "Game.rmmzproject" : "Game.rpgproject");
  std::ofstream(projectFile) << project.version << std::endl;

  if (!project.example.empty() && exists(project.example)) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(project.example)) {
      const auto destination = project.directory / relative(entry.path(), project.example);
      if (entry.is_directory() && !exists(destination)) {
        create_directories(destination);
      } else if (entry.is_regular_file()) {
        RPGM_DEBUG("Copying {}", destination.generic_string());
        std::filesystem::copy_file(entry.path(), destination);
      }
    }
  }

  // The example's System.json and package.json have its own title, the new project gets the one that was entered
  if (!project.gameTitle.empty()) {
    editJson(project.directory / "data/System.json", [&project](nlohmann::ordered_json& system) { system["gameTitle"] = project.gameTitle; });
    editJson(project.directory / "package.json", [&project](nlohmann::ordered_json& package) {
      package["name"] = packageNameFromTitle(project.gameTitle);
      if (package.contains("window") && package["window"].is_object()) {
        package["window"]["title"] = project.gameTitle;
      }
    });
  }
  return projectFile;
}

} // namespace ProjectFiles
