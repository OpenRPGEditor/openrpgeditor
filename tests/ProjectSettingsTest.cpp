#include "Database/Database.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/ProjectFiles.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Utils/Log.hpp"

#include <atomic>
#include <chrono>
#include <fstream>
#include <string>
#include <string_view>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

struct Fixture {
  fs::path root;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

Json read(const fs::path& file) {
  return Json::parse(std::ifstream(file), nullptr, false);
}

bool checkEmptyProject(const fs::path& root) {
  Database database(root.string(), "Game.rpgproject", "1.6");
  constexpr std::string_view title = "星の海|unused";
  constexpr std::string_view locale = "ja_JP|unused";
  database.createEmptyProject(title.substr(0, title.find('|')), locale.substr(0, locale.find('|')));
  if (!database.system || database.system->gameTitle() != "星の海" || database.system->locale() != "ja_JP") {
    return false;
  }

  database.createEmptyProject(database.system->gameTitle(), database.system->locale());
  if (!database.system || database.system->gameTitle() != "星の海" || database.system->locale() != "ja_JP") {
    return false;
  }

  database.createEmptyProject({}, {});
  return database.system && database.system->gameTitle().empty() && database.system->locale().empty();
}

bool checkDatabase(const fs::path& root, bool extensions) {
  const auto data = root / "data";
  for (auto name : {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "Troops", "States", "MapInfos", "Animations", "Tilesets", "CommonEvents"}) {
    std::ofstream(data / std::format("{}.json", name)) << "[null]";
  }

  std::ofstream(data / "System.json") << R"({"gameTitle":"Original"})";
  const auto constants = data / "Constants.json";
  std::ofstream(constants) << R"({"variables":[[1,"Hero"]],"foreign":{"value":7}})";
  std::ofstream(data / "Templates.json") << R"({"templates":[]})";
  if (extensions) {
    std::ofstream(root / "oreconfig/Documentation.json") << R"({"docs":[{"names":["Welcome"],"texts":["Hello"]}]})";
  }

  const auto manifest = root / "js/plugins.js";
  std::ofstream(manifest) << R"(var $plugins=[{"name":"Example","status":true}];)";
  auto& queue = FileQueue::instance();
  queue.setBasepath(root.string());
  Database db(root.string(), "Game.rpgproject", "1.6");
  db.load();
  queue.wait();
  if (queue.snapshot().failed || !db.system || db.gameConstants.has_value() != extensions || db.docs.has_value() != extensions || db.templates.has_value() != extensions ||
      db.locales.has_value() != extensions) {
    return false;
  }

  if (extensions) {
    if (db.docs->docs.size() != 1 || db.gameConstants->variables[1] != "Hero") {
      return false;
    }

    db.gameConstants->variables[1] = "Ally";
  }

  if (!db.plugins || !db.plugins->valid() || db.plugins->plugins.size() != 1) {
    return false;
  }

  db.plugins->plugins.front().status = false;
  db.system->setGameTitle("Saved");
  db.serializeProject();
  queue.wait();
  const auto written = Plugins::load(manifest);
  if (!written.valid() || written.plugins.size() != 1 || written.plugins.front().status) {
    return false;
  }

  const std::string external = "var $plugins = [];";
  std::ofstream(manifest) << external;
  std::atomic_int warnings{};
  rpgm::setLogHook([&](rpgm::LogLevel level, std::string_view message) {
    if (level == rpgm::LogLevel::Warning && message.contains("plugins.js")) {
      ++warnings;
    }
  });

  db.serializeProject();
  queue.wait();
  rpgm::setLogHook({});
  std::ifstream input(manifest);
  std::string contents;
  if (warnings != 1 || !std::getline(input, contents) || !input.eof() || contents != external) {
    return false;
  }

  const auto saved = read(constants);
  return !queue.snapshot().failed && read(data / "System.json").value("gameTitle", "") == "Saved" && saved["foreign"]["value"] == 7 && saved["variables"][0][1] == (extensions ? "Ally" : "Hero") &&
         !fs::exists(root / "editor") && fs::exists(root / "oreconfig") == extensions;
}
} // namespace

int main() {
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-settings-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (ec || !fs::create_directory(root, ec)) {
    return 1;
  }

  Fixture fixture{root};
  const auto legacy = root / "legacy";
  const auto enabled = root / "enabled";
  auto first = ProjectFiles::create({.directory = legacy, .version = "RPGMV 1.6.2"});
  auto second = ProjectFiles::create({.directory = enabled, .version = "RPGMV 1.6.2", .extensionsEnabled = true});
  if (!first || !second || rpgm::projectExtensionsEnabled(*first) || !rpgm::projectExtensionsEnabled(*second) || fs::exists(legacy / "editor", ec)) {
    return 2;
  }

  if (!checkEmptyProject(legacy) || !checkEmptyProject(enabled)) {
    return 24;
  }

  auto& settings = TransientSettingsManager::instance();
  if (!settings.loadProject(*first) || settings.canSaveProject(legacy)) {
    return 3;
  }

  settings.setValue("workspace/layout", "Docked");
  if (settings.saveProject(legacy) || fs::exists(legacy / ".ore", ec)) {
    return 4;
  }

  if (!settings.loadProject(enabled) || !settings.canSaveProject(*second) || settings.isDirty() || !settings.getJson().empty()) {
    return 5;
  }

  settings.setValue("workspace/layout", "Floating");
  if (settings.saveProject(legacy) || !settings.saveProject(*second) || settings.isDirty()) {
    return 6;
  }

  const auto transient = enabled / ".ore/transient.json";
  if (read(transient)["workspace"]["layout"] != "Floating") {
    return 7;
  }

  std::ofstream(transient) << R"({"workspace":{"layout":"external"}})";
  settings.setValue("workspace/layout", "Moved");
  if (settings.saveProject(enabled) || !settings.isDirty() || read(transient)["workspace"]["layout"] != "external") {
    return 8;
  }

  fs::create_directory(legacy / ".ore", ec);
  const auto local = legacy / ".ore/transient.json";
  if (!settings.loadProject(legacy)) {
    return 22;
  }

  settings.setValue("workspace/layout", "Docked");
  if (settings.save(local) || fs::exists(local, ec)) {
    return 23;
  }

  std::ofstream(local) << R"({"imguiState":"preserved","other":{"enabled":true}})";
  if (!settings.loadProject(legacy) || !settings.canSaveProject(legacy) || settings.getValue<std::string>("workspace/layout", "global") != "global") {
    return 9;
  }

  settings.setValue("workspace/layout", "Local");
  if (!settings.saveProject(legacy) || read(local)["imguiState"] != "preserved" || read(local)["other"]["enabled"] != true || rpgm::projectExtensionsEnabled(legacy)) {
    return 10;
  }

  std::ofstream(transient) << "broken";
  if (settings.loadProject(enabled) || settings.canSaveProject(enabled) || settings.isDirty() || !settings.getJson().empty()) {
    return 11;
  }

  settings.setValue("other", false);
  if (settings.saveProject(enabled) || !read(transient).is_discarded()) {
    return 12;
  }

  fs::remove(transient, ec);

  const auto shared = enabled / "oreconfig/config.json";
  ProjectConfig config;
  std::ofstream(shared) << R"({"mapStateList":[[1,2]],"future":{"v":101}})";
  if (!config.load(shared) || config.mapStateList[1] != MapStateType::LowPriority) {
    return 13;
  }

  config.mapStateList[2] = MapStateType::WorkInProgress;
  if (!config.serialize(shared) || read(shared)["future"]["v"] != 101 || read(shared)["mapStateList"].size() != 2) {
    return 14;
  }

  for (const auto* invalid : {"{", R"({"mapStateList":[[0,-1]]})", R"({"mapStateList":[[1,0],[1,1]]})", R"({"mapStateList":[[1,1],[2,"bad"]]})"}) {
    std::ofstream(shared) << invalid;
    if (config.load(shared) || !config.mapStateList.empty() || config.serialize(shared)) {
      return 15;
    }

    std::string contents;
    std::ifstream(shared) >> contents;
    if (contents != invalid) {
      return 16;
    }
  }

  std::ofstream(shared) << R"({"future":100})";
  if (!config.load(shared) || !config.mapStateList.empty()) {
    return 17;
  }

  if (config.serialize(legacy / "oreconfig/config.json")) {
    return 18;
  }

  if (!checkDatabase(legacy, false)) {
    return 19;
  }

  if (!checkDatabase(enabled, true) || read(shared)["future"] != 100) {
    return 20;
  }

  auto copied = ProjectFiles::create({.directory = root / "copy", .version = "RPGMV 1.6.2", .example = enabled});
  if (!copied || rpgm::projectExtensionsEnabled(*copied) || fs::exists(root / "copy/.ore", ec)) {
    return 21;
  }

  return 0;
}
