#include "Database/ProjectFiles.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Utils/AtomicFile.hpp"

#include "Database/Versions.hpp"
#include "Utils/Log.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <fstream>

namespace ProjectFiles {
namespace {
constexpr auto DEFAULT_PACKAGE_NAME = "untitled-game"sv;
constexpr size_t MAX_PACKAGE_NAME_LENGTH = 214;

constexpr bool isPackageNameCharacter(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
}

std::string trimmed(const std::string& text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }

  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// Reads a JSON file, changes it, and writes it back, keeping the order of its keys
template <typename Apply>
bool editJson(const std::filesystem::path& path, const Apply& apply) {
  using Json = nlohmann::ordered_json;
  std::error_code ec;
  const auto status = std::filesystem::symlink_status(path, ec);
  if (status.type() == std::filesystem::file_type::not_found) {
    return true;
  }

  if (ec || !std::filesystem::is_regular_file(status)) {
    return false;
  }

  const auto read = [&] {
    std::ifstream input(path);
    return input ? Json::parse(input, nullptr, false) : Json{};
  };

  const auto original = read();
  if (!original.is_object()) {
    return false;
  }

  auto edited = original;
  apply(edited);
  if (edited == original) {
    return true;
  }

  const auto bytes = edited.dump(4, ' ', false, Json::error_handler_t::replace);
  rpgm::AtomicFile output(path);
  return Json::parse(bytes, nullptr, false) == edited && output.stage(bytes) && read() == original && output.commit();
}
} // namespace

std::optional<ProjectVersion> readVersion(const std::filesystem::path& projectFile) {
  std::ifstream file(projectFile);
  std::string line;
  std::getline(file, line);
  ProjectVersion result{.version = trimmed(line)};
  if (std::ranges::find(KNOWN_RPG_MV_VERSIONS, result.version) != KNOWN_RPG_MV_VERSIONS.end()) {
    return result;
  }

  if (std::ranges::find(KNOWN_RPG_MZ_VERSIONS, result.version) != KNOWN_RPG_MZ_VERSIONS.end()) {
    result.isMZ = true;
    return result;
  }

  return std::nullopt;
}

bool isValidPackageName(const std::string_view name) {
  return !name.empty() && name.size() <= MAX_PACKAGE_NAME_LENGTH && name.front() != '.' && name.front() != '_' && std::ranges::all_of(name, isPackageNameCharacter);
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

  if (name.size() > MAX_PACKAGE_NAME_LENGTH) {
    name.resize(MAX_PACKAGE_NAME_LENGTH);
  }

  while (!name.empty() && name.back() == '-') {
    name.pop_back();
  }

  return name.empty() ? std::string(DEFAULT_PACKAGE_NAME) : name;
}

void updatePackage(const std::filesystem::path& projectDirectory, const std::string_view gameTitle) {
  if (!editJson(projectDirectory / "package.json", [gameTitle](nlohmann::ordered_json& package) {
        if (!package.contains("name") || !package["name"].is_string() || !isValidPackageName(package["name"].get<std::string>())) {
          package["name"] = packageNameFromTitle(gameTitle);
        }

        if (package.contains("window") && package["window"].is_object()) {
          package["window"]["title"] = gameTitle;
        }
      })) {
    RPGM_WARN("Could not update package.json in {}", projectDirectory.string());
  }
}

std::optional<std::filesystem::path> create(const NewProject& project) {
  static constexpr std::array<std::string_view, 23> directories{{
      "data"sv,           "fonts"sv,       "audio/bgm"sv, "audio/bgs"sv,      "audio/me"sv,     "audio/se"sv,      "img/animations"sv, "img/battlebacks1"sv, "img/battlebacks2"sv,
      "img/characters"sv, "img/enemies"sv, "img/faces"sv, "img/parallaxes"sv, "img/pictures"sv, "img/sv_actors"sv, "img/sv_enemies"sv, "img/system"sv,       "img/tilesets"sv,
      "img/titles1"sv,    "img/titles2"sv, "js/libs"sv,   "js/plugins"sv,     "movies"sv,
  }};

  namespace fs = std::filesystem;
  std::error_code error;
  if (!project.example.empty()) {
    if (!fs::is_directory(project.example, error)) {
      return std::nullopt;
    }

    const auto destination = fs::weakly_canonical(project.directory, error);
    if (error) {
      return std::nullopt;
    }

    const auto example = fs::canonical(project.example, error);
    if (error) {
      return std::nullopt;
    }

    const auto relative = destination.lexically_relative(example);
    if (!relative.empty() && *relative.begin() != "..") {
      return std::nullopt;
    }
  }

  if (!fs::create_directories(project.directory, error)) {
    return std::nullopt;
  }

  if (project.extensionsEnabled && !fs::create_directory(project.directory / "oreconfig", error)) {
    return std::nullopt;
  }

  for (const auto& directory : directories) {
    fs::create_directories(project.directory / directory, error);
    if (error) {
      return std::nullopt;
    }
  }

  if (!project.example.empty()) {
    fs::recursive_directory_iterator it(project.example, error);
    for (; !error && it != fs::recursive_directory_iterator{}; it.increment(error)) {
      const auto relative = it->path().lexically_relative(project.example);
      if (relative == ".ore" || relative == "editor" || (!project.extensionsEnabled && relative == "oreconfig")) {
        it.disable_recursion_pending();
        continue;
      }

      if (relative == "Game.rpgproject" || relative == "Game.rmmzproject") {
        continue;
      }

      const auto destination = project.directory / relative;
      const auto status = it->symlink_status(error);
      if (error) {
        break;
      }

      if (fs::is_directory(status)) {
        fs::create_directories(destination, error);
      } else if (fs::is_regular_file(status)) {
        fs::copy_file(it->path(), destination, error);
      }

      if (error) {
        break;
      }
    }

    if (error) {
      RPGM_WARN("Cannot copy project template: {}", error.message());
      return std::nullopt;
    }
  }

  // The example's System.json and package.json have its own title, the new project gets the one that was entered
  if (!project.gameTitle.empty()) {
    if (!editJson(project.directory / rpgm::files::projectRelative(rpgm::files::SYSTEM), [&project](nlohmann::ordered_json& system) {
          system["gameTitle"] = project.gameTitle;
        })) {
      return std::nullopt;
    }

    if (!editJson(project.directory / "package.json", [&project](nlohmann::ordered_json& package) {
          package["name"] = packageNameFromTitle(project.gameTitle);
          if (package.contains("window") && package["window"].is_object()) {
            package["window"]["title"] = project.gameTitle;
          }
        })) {
      return std::nullopt;
    }
  }

  const auto projectFile = project.directory / (project.isMZ ? "Game.rmmzproject" : "Game.rpgproject");
  if (!rpgm::writeFileAtomic(projectFile, project.version + '\n', rpgm::AtomicFile::Mode::Create)) {
    return std::nullopt;
  }

  return projectFile;
}

} // namespace ProjectFiles
