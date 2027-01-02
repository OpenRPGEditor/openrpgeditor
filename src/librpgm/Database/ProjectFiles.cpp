#include "Database/ProjectFiles.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonFormat.hpp"
#include "Utils/AtomicFile.hpp"

#include "Database/Audio.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/Globals.hpp"
#include "Database/Map.hpp"
#include "Database/PackageManifest.hpp"
#include "Database/SystemFields.hpp"
#include "Database/Vehicle.hpp"
#include "Database/Versions.hpp"
#include "Database/WindowTone.hpp"
#include "Utils/Log.hpp"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elifdef __linux__
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/syscall.h>
#include <unistd.h>
#elifdef __APPLE__
#include <stdio.h>
#endif

namespace ProjectFiles {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
constexpr std::string_view DEFAULT_PACKAGE_NAME = "untitled-game";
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
  std::error_code ec;
  const auto status = std::filesystem::symlink_status(path, ec);
  if (status.type() == std::filesystem::file_type::not_found) {
    return true;
  }

  if (ec || !std::filesystem::is_regular_file(status)) {
    return false;
  }

  const auto input = rpgm::DatabaseDocuments::read(path);
  if (!input || !input->value().is_object()) {
    return false;
  }

  auto edited = input->value();
  apply(edited);
  if (edited == input->value()) {
    return true;
  }

  const auto bytes = edited.dump(rpgm::jsonIndent(path), ' ', false, Json::error_handler_t::replace);
  rpgm::AtomicFile output(path);
  return Json::parse(bytes, nullptr, false) == edited && output.stageChecked(bytes, input->source()) && output.commit();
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

namespace {
fs::path overlay(const fs::path& example, InitialData data) {
  switch (data) {
  case InitialData::Tutorial:
    return example.parent_path() / "newdata-1";
  case InitialData::MapSet:
    return example.parent_path() / "newdata-2";
  case InitialData::HdLayout:
    return example.parent_path() / "newdata-3";
  default:
    return {};
  }
}

fs::path core(const fs::path& example, bool mz) {
  return example / "js" / (mz ? "rmmz_core.js" : "rpg_core.js");
}

bool regular(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(fs::symlink_status(path, ec));
}

std::span<const std::string_view> versions(bool mz) {
  return mz ? std::span<const std::string_view>(KNOWN_RPG_MZ_VERSIONS) : std::span<const std::string_view>(KNOWN_RPG_MV_VERSIONS);
}

bool publish(const fs::path& stage, const fs::path& directory) {
  // An ordinary POSIX rename may replace a directory another process
  // created while a large sample was copying, even if it is still empty.
#ifdef _WIN32
  return MoveFileExW(stage.c_str(), directory.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
#elif defined(__linux__) && defined(SYS_renameat2)
  return ::syscall(SYS_renameat2, AT_FDCWD, stage.c_str(), AT_FDCWD, directory.c_str(), RENAME_NOREPLACE) == 0;
#elifdef __APPLE__
  return ::renamex_np(stage.c_str(), directory.c_str(), RENAME_EXCL) == 0;
#else
  // No portable no-replace rename for a directory.
  return false;
#endif
}

struct StagingFolder {
  StagingFolder() = default;
  StagingFolder(const StagingFolder&) = delete;
  StagingFolder& operator=(const StagingFolder&) = delete;
  StagingFolder(StagingFolder&&) = delete;
  StagingFolder& operator=(StagingFolder&&) = delete;

  fs::path path;

  ~StagingFolder() {
    if (!path.empty()) {
      std::error_code ec;
      fs::remove_all(path, ec);
    }
  }

  bool reserve(const fs::path& parent) {
    const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    std::error_code ec;
    for (int slot = 0; slot < 64; ++slot) {
      const auto name = parent / std::format(".ore-new-{}-{}", tick, slot);
      if (fs::create_directory(name, ec)) {
        path = name;
        return true;
      }

      if (ec && ec != std::errc::file_exists) {
        break;
      }
    }

    return false;
  }
};

bool inTemplate(const fs::path& target, const fs::path& source) {
  std::error_code ec;
  const auto root = fs::canonical(source, ec);
  if (ec) {
    return true;
  }

  const auto relative = target.lexically_relative(root);
  return !relative.empty() && *relative.begin() != "..";
}

void setField(Json& object, const std::string& key, Json value) {
  if (const auto field = object.find(key); field != object.end()) {
    *field = std::move(value);
  } else {
    object.emplace(key, std::move(value));
  }
}

// MZ overlays merge objects but replace arrays and retain explicit nulls.
// Finish each child before inserting siblings, which can move ordered_json entries.
void mergeFields(Json& target, const Json& patch) {
  struct Level {
    Json* object;
    Json::const_iterator next;
    Json::const_iterator end;
  };

  std::vector<Level> levels;
  levels.emplace_back(&target, patch.begin(), patch.end());
  while (!levels.empty()) {
    auto& level = levels.back();
    if (level.next == level.end) {
      levels.pop_back();
      continue;
    }

    const auto value = level.next++;
    const auto field = level.object->find(value.key());
    if (field == level.object->end()) {
      level.object->emplace(value.key(), Json(*value));
    } else if (field->is_object() && value->is_object()) {
      levels.emplace_back(&*field, value->begin(), value->end());
    } else {
      *field = *value;
    }
  }
}

bool validStarter(const fs::path& root) {
  rpgm::DatabaseDocuments files(root / "data");
  const auto read = [&](std::string_view name) -> const Json& {
    return files.value(files.directory() / name);
  };
  const auto& system = read(rpgm::files::SYSTEM);
  const auto& maps = read(rpgm::files::MAP_INFOS);
  const auto& sets = read(rpgm::files::TILESETS);
  const auto& first = read(rpgm::files::mapName(1));
  if (!system.contains("gameTitle") || !system.at("gameTitle").is_string() || !maps.is_array() || maps.size() < 2 || !maps.at(1).is_object() || !maps.at(1).contains("id") ||
      maps.at(1).at("id") != 1 || !sets.is_array() || !first.contains("tilesetId") || !first.at("tilesetId").is_number_integer() || first.at("tilesetId") <= 0 ||
      first.at("tilesetId") >= sets.size()) {
    return false;
  }

  const auto& set = sets.at(first.at("tilesetId").get<size_t>());
  if (!set.contains("tilesetNames") || !set.at("tilesetNames").is_array() || set.at("tilesetNames").size() != 9 || !set.contains("flags") || !set.at("flags").is_array()) {
    return false;
  }

  for (const auto* key : {"width", "height"}) {
    if (!first.contains(key) || !first.at(key).is_number_integer() || first.at(key) < 1 || first.at(key) > 9999) {
      return false;
    }
  }

  const size_t count = first.at("width").get<size_t>() * first.at("height").get<size_t>() * 6;
  return first.contains("events") && first.at("events").is_array() && first.contains("data") && first.at("data").is_array() && first.at("data").size() == count;
}

// Index all layers first. Each output file is copied once, even when an MZ
// tutorial supplies a localized replacement for one of the basic records.
struct TemplateFiles {
  std::set<fs::path> directories;
  std::map<fs::path, fs::path> files;
  Json changes = Json::object();

  bool add(const fs::path& root, const NewProject& project, const std::stop_token& stop, bool extra = false) {
    std::error_code ec;
    if (!fs::is_directory(fs::symlink_status(root, ec))) {
      return false;
    }

    fs::recursive_directory_iterator it(root, ec);
    for (; !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
      if (stop.stop_requested()) {
        return false;
      }

      const auto relative = it->path().lexically_relative(root);
      if (relative == ".ore" || relative == "editor" || (!project.extensionsEnabled && relative == "oreconfig") ||
          (project.initialData && (relative == ".git" || relative == "lang" || relative == "save"))) {
        it.disable_recursion_pending();
        continue;
      }

      if (relative == "Game.rpgproject" || relative == "Game.rmmzproject") {
        it.disable_recursion_pending();
        continue;
      }

      const auto status = it->symlink_status(ec);
      if (ec) {
        return false;
      }

      if (fs::is_directory(status)) {
        directories.insert(relative);
      } else if (fs::is_regular_file(status)) {
        if (extra && relative == "data/System_diff.json") {
          const auto diff = rpgm::DatabaseDocuments::read(it->path());
          if (!diff || !diff->value().is_object()) {
            return false;
          }

          mergeFields(changes, diff->value());
        } else {
          files.insert_or_assign(relative, it->path());
        }
      } else if (project.initialData) {
        // A configured starter must be self-contained. Never follow a link
        // out of the installation or silently publish an incomplete sample.
        return false;
      }
    }

    return !ec;
  }

  [[nodiscard]] bool copy(const fs::path& stage, const std::stop_token& stop) const {
    std::error_code ec;
    for (const auto& folder : directories) {
      fs::create_directories(stage / folder, ec);
      if (ec || stop.stop_requested()) {
        return false;
      }
    }

    for (const auto& [relative, source] : files) {
      if (stop.stop_requested() || !regular(source) || !fs::copy_file(source, stage / relative, ec)) {
        return false;
      }
    }

    return true;
  }
};

bool writeBlank(const fs::path& root, const NewProject& project) {
  const auto data = root / "data";
  const auto write = [&](const fs::path& name, const Json& value) {
    const auto bytes = value.dump(rpgm::jsonIndent(data / name), ' ', false, Json::error_handler_t::replace);
    return Json::parse(bytes, nullptr, false) == value && rpgm::writeFileAtomic(data / name, bytes, rpgm::AtomicFile::Mode::Create);
  };

  for (const auto file : rpgm::files::CORE) {
    if (file == rpgm::files::SYSTEM || file == rpgm::files::MAP_INFOS || file == rpgm::files::TILESETS) {
      continue;
    }

    if (!write(file, Json::array({nullptr}))) {
      return false;
    }
  }

  Map map(17, 13);
  map.setTilesetId(1);
  map.setEncounterStep(30);
  const Json info{{"id", 1}, {"name", "MAP001"}, {"parentId", 0}, {"order", 1}, {"expanded", false}, {"scrollX", 0}, {"scrollY", 0}};
  const Json set{{"id", 1}, {"name", "001"}, {"mode", 1}, {"flags", Json::array({16})}, {"tilesetNames", std::array<std::string, 9>{}}, {"note", ""}};
  Json system{
      {"gameTitle", project.gameTitle},
      {"locale", project.locale},
      {"currencyUnit", ""},
      {"windowTone", rpgm::neutralWindowTone()},
      {"editMapId", 1},
      {"startMapId", 1},
      {"startX", 8},
      {"startY", 6},
      {"switches", Json::array({""})},
      {"variables", Json::array({""})},
      {"partyMembers", Json::array()},
      {"titleBgm", Audio{}},
      {"battleBgm", Audio{}},
      {"victoryMe", Audio{}},
      {"defeatMe", Audio{}},
      {"gameoverMe", Audio{}},
      {"boat", Vehicle{}},
      {"ship", Vehicle{}},
      {"airship", Vehicle{}},
      {"sounds", std::array<Audio, magic_enum::enum_count<SoundType>()>{}},
      {"terms", rpgm::defaultTerms(project.isMZ)},
  };
  system.update(rpgm::defaultSystemOptions(project.isMZ));
  if (project.isMZ) {
    system.emplace("tileSize", 48);
    constexpr int fontSize = 26;
    constexpr int windowOpacity = 192;
    system.emplace("titleCommandWindow", Json{{"background", magic_enum::enum_integer(TextBackground::Window)}, {"offsetX", 0}, {"offsetY", 0}});
    system.emplace("advanced", Json{
                                   {"screenWidth", 816},
                                   {"screenHeight", 624},
                                   {"uiAreaWidth", 816},
                                   {"uiAreaHeight", 624},
                                   {"windowOpacity", windowOpacity},
                                   {"fontSize", fontSize},
                                   {"fallbackFonts", "Verdana, sans-serif"},
                               });
  }

  PackageManifest package;
  return write(rpgm::files::mapName(1), map) && write(rpgm::files::MAP_INFOS, Json::array({nullptr, info})) && write(rpgm::files::TILESETS, Json::array({nullptr, set})) &&
         write(rpgm::files::SYSTEM, system) && package.open(root / "package.json") && package.regenerate(project.gameTitle, project.isMZ, 816, 624);
}
} // namespace

bool validFolderName(std::string_view name) {
  if (name.empty() || name.back() == '.' || name.back() == ' ' || name.find_first_of("<>:\"/\\|?*") != std::string_view::npos || std::ranges::any_of(name, [](unsigned char ch) {
        return ch < 32;
      })) {
    return false;
  }

  std::string stem(name.substr(0, name.find('.')));
  while (stem.ends_with(' ')) {
    stem.pop_back();
  }

  for (auto& ch : stem) {
    if (ch >= 'a' && ch <= 'z') {
      ch = static_cast<char>(ch - 'a' + 'A');
    }
  }

  const bool device = stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem.back() >= '1' && stem.back() <= '9';
  return !device && stem != "CON" && stem != "PRN" && stem != "AUX" && stem != "NUL";
}

bool available(const fs::path& example, bool mz, InitialData data, bool allowMissing) {
  if (data == InitialData::Blank) {
    if (allowMissing) {
      return true;
    }

    std::error_code ec;
    return example.is_absolute() && example.filename() == (mz ? "newdata" : "NewData") && fs::is_directory(example.parent_path(), ec);
  }

  if (example.empty() || !regular(core(example, mz)) || !regular(example / "index.html") || !regular(example / "package.json")) {
    return false;
  }

  const auto first = rpgm::files::mapName(1);
  for (const auto file : {rpgm::files::SYSTEM, rpgm::files::MAP_INFOS, std::string_view(first), rpgm::files::TILESETS}) {
    if (!regular(example / "data" / file)) {
      return false;
    }
  }

  const auto extra = overlay(example, data);
  return data == InitialData::Basic || (mz && !extra.empty() && regular(extra / "data/System_diff.json"));
}

std::string initialVersion(const fs::path& example, bool mz, int selected) {
  const auto known = versions(mz);
  if (selected >= 0 && static_cast<size_t>(selected) < known.size()) {
    return std::string(*std::next(known.begin(), selected));
  }

  const auto file = core(example, mz);
  if (!example.empty() && regular(file)) {
    // Read only the header of the trusted engine script. Do not execute it.
    std::ifstream stream(file, std::ios::binary);
    std::string header(65536, '\0');
    stream.read(header.data(), static_cast<std::streamsize>(header.size()));
    header.resize(static_cast<size_t>(stream.gcount()));
    constexpr std::string_view key = "Utils.RPGMAKER_VERSION";
    const auto at = header.find(key);
    if (at != std::string::npos) {
      const auto start = header.find_first_not_of(" \t=", at + key.size());
      if (start != std::string::npos && (header.at(start) == '"' || header.at(start) == '\'')) {
        const auto end = header.find(header.at(start), start + 1);
        if (end == std::string::npos) {
          return std::string(known.back());
        }

        const auto version = std::string(mz ? "RPGMZ " : "RPGMV ") + header.substr(start + 1, end - start - 1);
        if (std::ranges::contains(known, version)) {
          return version;
        }
      }
    }
  }

  return std::string(known.back());
}

std::optional<fs::path> create(const NewProject& project, const std::stop_token& stop) {
  if (project.directory.empty() || stop.stop_requested()) {
    return std::nullopt;
  }

  const bool blank = project.initialData == InitialData::Blank;
  const auto name = project.directory.filename().u8string();
  if (project.initialData && (!validFolderName(std::string(name.begin(), name.end())) || !available(project.example, project.isMZ, *project.initialData, project.allowMissingEngines) ||
                              !std::ranges::contains(versions(project.isMZ), project.version))) {
    return std::nullopt;
  }

  std::error_code ec;
  if (fs::symlink_status(project.directory, ec).type() != fs::file_type::not_found) {
    return std::nullopt;
  }

  const auto absolute = fs::absolute(project.directory, ec);
  if (ec) {
    return std::nullopt;
  }

  const auto parent = fs::weakly_canonical(absolute.parent_path(), ec);
  if (ec || absolute.filename().empty()) {
    return std::nullopt;
  }

  const auto destination = parent / absolute.filename();

  TemplateFiles files;
  if (!blank && !project.example.empty()) {
    if (inTemplate(destination, project.example) || !files.add(project.example, project, stop)) {
      return std::nullopt;
    }

    const auto extra = overlay(project.example, project.initialData.value_or(InitialData::Basic));
    if (!extra.empty()) {
      if (inTemplate(destination, extra) || !files.add(extra, project, stop, true)) {
        return std::nullopt;
      }

      if (!project.locale.empty()) {
        if (project.locale.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) {
          return std::nullopt;
        }

        const auto languages = extra / "lang";
        const auto translation = languages / project.locale;
        if (fs::is_directory(fs::symlink_status(languages, ec)) && fs::is_directory(fs::symlink_status(translation, ec)) && !files.add(translation, project, stop, true)) {
          return std::nullopt;
        }
      }
    }
  }

  if (!project.initialData) {
    fs::create_directories(parent, ec);
  }

  StagingFolder stage;
  if (stop.stop_requested() || !stage.reserve(parent)) {
    return std::nullopt;
  }

  static constexpr std::array<std::string_view, 23> folders{
      {
          "data",           "fonts",       "audio/bgm", "audio/bgs",      "audio/me",     "audio/se",      "img/animations", "img/battlebacks1", "img/battlebacks2",
          "img/characters", "img/enemies", "img/faces", "img/parallaxes", "img/pictures", "img/sv_actors", "img/sv_enemies", "img/system",       "img/tilesets",
          "img/titles1",    "img/titles2", "js/libs",   "js/plugins",     "movies",
      },
  };
  if (project.extensionsEnabled && !fs::create_directory(stage.path / "oreconfig", ec)) {
    return std::nullopt;
  }

  for (const auto& folder : folders) {
    fs::create_directories(stage.path / folder, ec);
    if (ec) {
      return std::nullopt;
    }
  }

  if (blank) {
    if (!writeBlank(stage.path, project)) {
      return std::nullopt;
    }
  } else if (!files.copy(stage.path, stop)) {
    return std::nullopt;
  } else if (!project.gameTitle.empty() || !files.changes.empty() || project.initialData) {
    const auto systemFile = stage.path / rpgm::files::projectRelative(rpgm::files::SYSTEM);
    const auto manifest = stage.path / "package.json";
    if (project.initialData && (!regular(systemFile) || !regular(manifest))) {
      return std::nullopt;
    }

    if (!editJson(systemFile, [&](Json& system) {
          mergeFields(system, files.changes);
          if (!project.gameTitle.empty()) {
            setField(system, "gameTitle", project.gameTitle);
          }
        })) {
      return std::nullopt;
    }

    if (!editJson(manifest, [&](Json& package) {
          if (!project.gameTitle.empty()) {
            setField(package, "name", packageNameFromTitle(project.gameTitle));
          }

          const auto window = package.find("window");
          if (window == package.end() || !window->is_object()) {
            return;
          }

          if (!project.gameTitle.empty()) {
            setField(*window, "title", project.gameTitle);
          }

          if (const auto settings = files.changes.find("advanced"); settings != files.changes.end() && settings->is_object()) {
            for (const auto* key : {"width", "height"}) {
              const auto dimension = settings->find(key == std::string_view("width") ? "screenWidth" : "screenHeight");
              if (dimension != settings->end() && dimension->is_number_integer() && *dimension > 0 && *dimension <= 32768) {
                setField(*window, key, *dimension);
              }
            }
          }
        })) {
      return std::nullopt;
    }
  }

  if (project.initialData && (stop.stop_requested() || !validStarter(stage.path))) {
    return std::nullopt;
  }

  const auto* const marker = project.isMZ ? "Game.rmmzproject" : "Game.rpgproject";
  if (stop.stop_requested() || !rpgm::writeFileAtomic(stage.path / marker, project.version + '\n', rpgm::AtomicFile::Mode::Create) || stop.stop_requested() || !publish(stage.path, destination)) {
    return std::nullopt;
  }

  stage.path.clear();
  return project.directory / marker;
}

} // namespace ProjectFiles
