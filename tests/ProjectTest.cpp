#include "Editor/Project/Project.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/MapData.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Utils/Log.hpp"
#include <filesystem>
#include <iostream>
#include <magic_enum/magic_enum.hpp>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
bool checkFirstEvent() {
  editor::MapState map;
  map.document.reset(2, 2, editor::MapDocument::Layer(4));
  const auto event = editor::defaultEvent(1, 0, 1);
  if (!map.eventRecords().is_array() || !map.eventRecords().empty() || !map.previewEvent(1, event) || !map.finishEventPreview(1, false) || !map.eventRecords().empty() || map.canUndoEvent() ||
      map.isModified()) {
    return false;
  }

  if (!map.editEvent(1, event) || map.eventRecords().size() != 2 || !map.eventRecords().front().is_null() || map.eventData(1) != event || !map.isModified()) {
    return false;
  }

  return map.undoEvent() == 1 && map.eventRecords().empty() && !map.isModified() && map.undoEvent(true) == 1 && map.eventAt(0, 1) >= 0 && map.eventData(1) == event;
}

bool checkInsertion(const editor::Project& project) {
  using editor::Json;
  editor::MapState state;
  if (state.load(project, project.maps.front()).hasErrors()) {
    return false;
  }

  const auto root = state.path.parent_path().parent_path() / "template-test";
  state.path = root / "data/Map002.json";
  const auto config = root / "oreconfig";
  std::error_code error;
  editor::fs::remove(config, error);
  auto event = editor::defaultEvent(3, 0, 0);
  std::vector<std::string> warnings;
  if (state.insertEventTemplate(event, 1, 0, 0, Direction::Down, warnings) || !editor::fs::create_directories(config, error)) {
    return false;
  }

  const auto& saved = rpgm::mapData::events(state.source());
  if (&state.eventRecords() != &saved) {
    return false;
  }

  const auto initial = state.eventRecords();
  auto invalid = event;
  invalid.at("pages").at(0).at("image") = false;
  if (state.insertEventTemplate(invalid, 1, 0, 0, Direction::Down, warnings) || state.insertEventTemplate(event, 0, 0, 0, Direction::Down, warnings) ||
      state.insertEventTemplate(event, 1, 3, 0, Direction::Down, warnings) || state.eventRecords() != initial || state.canUndoEvent()) {
    return false;
  }

  if (!state.insertEventTemplate(event, 7, 0, 0, Direction::Up, warnings) || state.eventRecords().size() != 8 || &state.eventRecords() == &saved || state.undoEvent() != 7 ||
      &state.eventRecords() != &saved || state.eventRecords() != initial) {
    return false;
  }

  auto first = editor::defaultEvent(1, 0, 0);
  const auto command = [](EventCode code, Json parameters) {
    return Json{{"code", magic_enum::enum_integer(code)}, {"indent", 0}, {"parameters", std::move(parameters)}};
  };

  first.at("pages").at(0).at("list").at(0) =
      command(EventCode::Set_Event_Location, {2, magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event), 3, 0, magic_enum::enum_integer(Direction::Retain)});
  auto second = editor::defaultEvent(2, 1, 0);
  second.at("name") = "LEVEL";
  if (!state.previewEvent(1, first) || state.insertEventTemplate(event, 2, 1, 0, Direction::Up, warnings) || !state.finishEventPreview(1, true) || !state.editEvent(2, second) ||
      !state.editEvent(3, event)) {
    return false;
  }

  const auto before = state.eventRecords();
  const auto actorCount = state.actors.size();
  event.emplace("plugin", "retained");
  event.at("pages").at(0).at("list").at(0) = command(EventCode::Show_Animation, {3, 1, false});
  event.at("pages").push_back(editor::defaultEventPage());
  event.at("pages").at(1).at("list").at(0) = command(EventCode::Script, {"custom()"});
  // Slot four was empty before the template displaced the event in slot three.
  event.at("pages").push_back(editor::defaultEventPage());
  event.at("pages").at(2).at("list").at(0) = command(EventCode::Show_Animation, {4, 1, false});
  if (!state.insertEventTemplate(event, 2, 2, 1, Direction::Up, warnings) || warnings.empty()) {
    return false;
  }

  const auto after = state.eventRecords();
  const auto& parameters = after.at(1).at("pages").at(0).at("list").at(0).at("parameters");
  const auto& inserted = after.at(2);
  const auto& pages = inserted.at("pages");
  const int missing = pages.at(2).at("list").at(0).at("parameters").at(0);
  if (std::cmp_less(missing, after.size())) {
    return false;
  }

  if (parameters.at(0) != 3 || parameters.at(2) != 4 || inserted.at("plugin") != "retained" || inserted.at("x") != 2 || inserted.at("y") != 1 ||
      pages.at(0).at("list").at(0).at("parameters").at(0) != 2 || pages.at(1).at("list").at(0).at("parameters").at(0) != "custom()" ||
      pages.at(0).at("image").at("direction") != magic_enum::enum_integer(Direction::Up) || pages.at(1).at("image").at("direction") != magic_enum::enum_integer(Direction::Up) ||
      after.at(3).at("name") != "LEVEL" || after.at(4).at("name") != "EV004") {
    return false;
  }

  return state.actors.size() == actorCount + 1 && state.undoEvent() == 2 && state.eventRecords() == before && state.actors.size() == actorCount && state.undoEvent(true) == 2 &&
         state.eventRecords() == after && state.actors.size() == state.routes.size() && state.actors.size() == state.graphics.size() && editor::fs::remove(config, error);
}

int regionTest(const std::filesystem::path& root) {
  const auto marker = root / "Game.rpgproject";
  const auto map = root / "data/Map002.json";
  const auto file = root / "oreconfig/Regions002.json";
  const auto extensions = root / "oreconfig";
  std::error_code ec;
  editor::fs::remove(file, ec);
  editor::fs::remove(root / "oreconfig/Regions003.json", ec);
  editor::fs::remove(extensions, ec);
  editor::Project project;
  editor::MapState state;
  if (project.open(marker).hasErrors() || project.extensionsEnabled || state.load(project, project.maps.front()).hasErrors() || state.regions.writable() || state.regions.setName(1, "Disabled")) {
    return 100;
  }

  std::ofstream(extensions) << "not a directory";
  if (editor::projectExtensionsEnabled(marker) || !editor::fs::remove(extensions, ec) || !editor::fs::create_directory(extensions, ec)) {
    return 101;
  }

  if (!editor::projectExtensionsEnabled(marker) || !state.reloadRegions(true) || !state.regions.writable()) {
    return 102;
  }

  if (state.regions.setName(0, "Erase") || state.regions.setName(256, "Invalid") || state.regions.setColor(1, 0x1000000) || state.isModified()) {
    return 103;
  }

  if (!state.regions.setName(1, "River") || !state.regions.setName(1, "") || state.isModified() || state.save().hasErrors() || editor::fs::exists(file, ec)) {
    return 104;
  }

  std::ofstream(marker) << "RPGMV 1.6.2";
  if (project.open(root).hasErrors() || !project.extensionsEnabled || state.load(project, project.maps.front()).hasErrors()) {
    return 105;
  }

  auto draft = state.regions;
  auto stale = state.regions;
  if (!draft.setName(1, "River") || !draft.setName(255, "森") || !draft.setColor(255, 0x492896) || state.isModified() || !state.regions.apply(draft) || !state.isModified()) {
    return 106;
  }

  if (!stale.setName(2, "Road") || state.regions.apply(stale) || state.reloadRegions(false) || !state.regions.undo() || state.isModified() || state.regions.canUndo() || !state.regions.redo()) {
    return 107;
  }

  if (state.save().hasErrors() || state.isModified() || !state.regions.undo() || !state.isModified() || !state.regions.redo() || state.isModified()) {
    return 108;
  }

  if (state.load(project, project.maps.front()).hasErrors() || state.regions.name(1) != "River" || state.regions.name(255) != "森" || state.regions.color(255) != 0x492896) {
    return 109;
  }

  auto metadata = editor::readFile(file);
  metadata["plugin"] = true;
  metadata["regions"]["1"]["other"] = 42;
  std::ofstream(file) << metadata;
  if (!state.reloadRegions(true) || !state.regions.setName(1, "") || !state.regions.setColor(255, std::nullopt) || state.save().hasErrors()) {
    return 110;
  }

  metadata = editor::readFile(file);
  if (metadata["plugin"] != true || metadata["regions"]["1"] != editor::Json{{"other", 42}} || metadata["regions"]["255"].contains("color")) {
    return 111;
  }

  // The definition file can change independently. A conflict must be
  // detected before either file is published, including first creation.
  const auto originalMap = editor::readFile(map);
  state.document.begin(1, editor::MapDocument::Tool::Pencil, 9);
  state.document.commit();
  state.regions.setName(8, "Town");
  std::ofstream(file) << metadata << ' ';
  if (!state.save().hasErrors() || !state.isModified() || editor::readFile(map) != originalMap || editor::readFile(file) != metadata) {
    return 112;
  }

  if (state.load(project, project.maps.front()).hasErrors()) {
    return 113;
  }

  auto other = state.regions;
  other.setName(7, "Another map");
  std::ofstream(root / "data/Map003.json") << originalMap;
  editor::fs::remove(root / "oreconfig/Regions003.json", ec);
  if (state.load(project, editor::MapEntry{3, "Next"}).hasErrors() || !state.regions.name(255).empty() || state.regions.apply(other) || !state.regions.setName(1, "Gate")) {
    return 114;
  }

  const auto created = root / "oreconfig/Regions003.json";
  std::ofstream(created) << "{}";
  if (!state.save().hasErrors() || editor::readFile(created) != editor::Json::object()) {
    return 115;
  }

  editor::fs::remove(created, ec);
  if (state.save().hasErrors() || editor::readFile(created)["mapId"] != 3 || editor::readFile(file) != metadata) {
    return 116;
  }

  state.regions.setName(1, "Road");
  const auto backup = root / "disabled";
  editor::fs::rename(extensions, backup, ec);
  if (ec) {
    return 121;
  }

  if (!state.save().hasErrors() || editor::readFile(backup / "Regions003.json")["regions"]["1"]["name"] != "Gate") {
    return 117;
  }

  editor::fs::rename(backup, extensions, ec);
  if (ec) {
    return 122;
  }

  for (const std::string invalid : {"broken", R"({"mapId":3,"regions":{}})", R"({"mapId":2,"regions":{"1":{"color":-1}}})", R"({"mapId":2,"regions":{"0":{}}})"}) {
    std::ofstream(file) << invalid;
    const auto result = state.load(project, project.maps.front());
    if (result.hasErrors() || result.entries().empty() || state.regions.writable() || state.regions.setName(1, "Replace")) {
      return 118;
    }

    state.document.begin(0, editor::MapDocument::Tool::Pencil, state.document.cells()[0] ? 0 : 5);
    state.document.commit();
    if (state.save().hasErrors() || state.isModified()) {
      return 119;
    }

    std::ifstream in(file);
    std::string line;
    if (!std::getline(in, line) || line != invalid) {
      return 120;
    }
  }

  editor::fs::remove(file, ec);
  editor::fs::remove(created, ec);
  editor::fs::remove(root / "data/Map003.json", ec);
  editor::fs::remove(extensions, ec);
  return 0;
}

bool cacheTest(const std::filesystem::path& root) {
  namespace fs = std::filesystem;
  // One opaque red pixel.
  constexpr unsigned char png[]{0x89, 0x50, 0x4e, 0x47, 0xd, 0xa,  0x1a, 0xa,  0x0,  0x0,  0x0, 0xd, 0x49, 0x48, 0x44, 0x52, 0x0,  0x0,  0x0,  0x1,  0x0,  0x0,  0x0,  0x1,
                                0x8,  0x6,  0x0,  0x0,  0x0, 0x1f, 0x15, 0xc4, 0x89, 0x0,  0x0, 0x0, 0xd,  0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0,
                                0x1f, 0x0,  0x5,  0x0,  0x1, 0xff, 0x89, 0x99, 0x3d, 0x1d, 0x0, 0x0, 0x0,  0x0,  0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
  const auto dir = root / "img" / "enemies";
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (ec) {
    return false;
  }

  for (const auto* name : {"A.png", "B.png", "C.png"}) {
    std::ofstream out(dir / name, std::ios::binary);
    if (!out.write(reinterpret_cast<const char*>(png), sizeof(png))) {
      return false;
    }
  }

  auto& resources = *ResourceManager::instance();
  resources.setBasepath(root.string());
  resources.setCacheLimits({2, 8});
  {
    const auto a = resources.loadEnemyImage("A");
    if (a.isNull() || resources.loadImage("enemies/./A.png") != a || resources.loadImage("enemies\\A") != a) {
      return false;
    }

    const auto variant = resources.loadEnemyImage("A", -240);
    if (variant == a || variant != resources.loadEnemyImage("A", 120) || variant.isNull() || variant.rgba8()[1] != 255 || a.rgba8()[0] != 255) {
      return false;
    }

    if (resources.cacheStats().entries != 2 || resources.cacheStats().bytes != 8) {
      return false;
    }

    resources.setCacheLimits({0, 0});
    if (resources.loadEnemyImage("A") != a || resources.cacheStats().entries != 2) {
      return false;
    }
  }

  resources.trimCache();
  if (resources.cacheStats().entries) {
    return false;
  }

  resources.setCacheLimits({2, 8});
  for (const auto* name : {"A", "B", "A", "C"}) {
    if (resources.loadEnemyImage(name).isNull()) {
      return false;
    }
  }

  const auto before = resources.cacheStats();
  if (before.entries != 2 || resources.loadEnemyImage("A").isNull() || resources.cacheStats().hits != before.hits + 1) {
    return false;
  }

  if (resources.loadEnemyImage("B").isNull() || resources.cacheStats().misses != before.misses + 1) {
    return false;
  }

  resources.setCacheLimits({512, 4});
  if (resources.cacheStats().entries != 1) {
    return false;
  }

  resources.setCacheLimits({});
  const auto misses = resources.cacheStats().misses;
  std::array<glacier::Image, 8> handles;
  {
    std::vector<std::jthread> loaders;
    for (auto& handle : handles) {
      loaders.emplace_back([&resources, &handle] {
        handle = resources.loadEnemyImage("C");
      });
    }
  }

  if (resources.cacheStats().misses != misses + 1 || !std::ranges::all_of(handles, [&](const auto& item) {
        return item == handles.front();
      })) {
    return false;
  }

  fs::create_hard_link(dir / "C.png", dir / "Alias.png", ec);
  if (!ec) {
    const auto alias = resources.loadEnemyImage("Alias");
    fs::remove(dir / "Alias.png", ec);
    if (alias != handles.front()) {
      return false;
    }
  }

  std::ofstream(dir / "C.png", std::ios::binary) << "bad";
  if (!resources.loadEnemyImage("C").isNull() || handles.front().isNull()) {
    return false;
  }

  std::ofstream(dir / "C.png", std::ios::binary).write(reinterpret_cast<const char*>(png), sizeof(png));
  if (resources.loadEnemyImage("C").isNull()) {
    return false;
  }

  const auto nested = root / "img/characters/People/Party";
  fs::create_directories(nested, ec);
  if (ec) {
    return false;
  }

  std::ofstream(nested / "!$Hero.v2.png", std::ios::binary).write(reinterpret_cast<const char*>(png), sizeof(png));
  const auto graphic = editor::EventGraphic::loadImage({{"characterName", "People/Party/!$Hero.v2"}, {"characterIndex", 6}});
  if (graphic.sheet.isNull() || !graphic.objectCharacter || graphic.source.width != 1.f / 3 || graphic.source.height != .25f) {
    return false;
  }

  if (resources.loadCharacterImage("People\\Party\\!$Hero.v2.png").isNull() || ResourceManager::characterPrefix("$Folder/Actor") != "") {
    return false;
  }

  if (!resources.loadCharacterImage("../enemies/A").isNull() || !resources.loadCharacterImage((dir / "A").generic_string()).isNull()) {
    return false;
  }

  fs::create_directory_symlink(dir, nested / "outside", ec);
  if (!ec && !resources.loadCharacterImage("People/Party/outside/A").isNull()) {
    return false;
  }

  return true;
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    return 2;
  }

  if (!ResourceManager::validSheetName("ElfForest\\00_A1") || !ResourceManager::validSheetName("folder/sheet") || ResourceManager::validSheetName("../sheet") ||
      ResourceManager::validSheetName("a\\..\\sheet") || ResourceManager::validSheetName("/sheet") || ResourceManager::validSheetName("C:\\sheet")) {
    return 88;
  }

  const editor::fs::path root = argv[1];
  if (!cacheTest(root)) {
    return 97;
  }

  auto data = root / "data";
  editor::fs::create_directories(data);
  std::ofstream(root / "Game.rpgproject") << "RPGMV 1.6.2";
  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test"})";
  std::ofstream(data / "MapInfos.json") << R"([null,{"id":2,"name":"Village"}])";
  std::ofstream(data / "Tilesets.json") << R"([null,{"name":"World","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  auto file = data / "Map002.json";
  editor::Json map = {
      {"width", 3}, {"height", 2}, {"tilesetId", 1}, {"data", std::vector<int>(36)}, {"extra", "preserve"}, {"events", editor::Json::parse(R"([null,null,{"id":2,"x":1,"y":0,"pages":[]}])")}};
  map["data"][24] = -2147483645;
  map["data"][25] = 1073741829;
  std::ofstream(file) << map;
  int calls = 0;
  rpgm::setLogHook([&](rpgm::LogLevel level, std::string_view message) {
    if (level == rpgm::LogLevel::Warning && message == "Map 2") {
      ++calls;
    }

    rpgm::setLogHook({});
  });

  RPGM_WARN("Map {}", 2);
  RPGM_WARN("Map {}", 2);
  if (calls != 1) {
    return 10;
  }

  editor::Project project;
  const auto index = editor::readFile(data / "MapInfos.json");
  std::ofstream(data / "MapInfos.json") << R"([null,42,{},{"id":2,"name":"Village"}])";
  const auto errors = project.open(root);
  if (!errors.hasErrors() || errors.entries().size() != 2) {
    return 11;
  }

  std::ofstream(data / "MapInfos.json") << index;
  constexpr std::array records{"Weapons.json", "Armors.json", "Enemies.json", "Troops.json"};
  for (const auto* name : records) {
    std::ofstream(data / name) << "[null]";
  }

  editor::MapState state;
  if (project.open(root / "Game.rpgproject").hasErrors() || state.load(project, project.maps.front()).hasErrors()) {
    return 7;
  }

  if (!checkFirstEvent() || !checkInsertion(project)) {
    return 201;
  }

  if (state.layers[4].cells()[0] != 3 || state.layers[4].cells()[1] != 5 || state.updated() != map) {
    return 100;
  }

  state.layers[4].begin(0, editor::MapDocument::Tool::Pencil, 9);
  state.layers[4].commit();
  if (state.updated()["data"][24] != -2147483639) {
    return 101;
  }

  state.layers[4].undo();
  // Opening a tab after an external edit must still use the original input.
  for (const auto* name : records) {
    const auto path = data / name;
    const auto input = project.documents->find(path);
    if (!input || input->source() != "[null]") {
      return 98;
    }

    std::ofstream(path) << "[]";
    if (project.documents->open(path) != input || project.documents->value(path) != editor::Json::array({nullptr})) {
      return 99;
    }
  }

  if (project.displayTitle() != "Port test") {
    return 89;
  }

  std::ofstream(data / "System.json") << R"({"gameTitle":""})";
  editor::Project unnamed;
  if (unnamed.open(root).hasErrors() || !unnamed.title.empty() || unnamed.displayTitle() != "Game") {
    return 90;
  }

  std::ofstream(root / "Custom.name.rmmzproject") << "RPGMZ 1.0.0";
  if (!project.open(root / "missing").hasErrors() || project.maps.empty() || project.projectFile != root / "Game.rpgproject") {
    return 84;
  }

  if (unnamed.open(root / "Custom.name.rmmzproject").hasErrors() || unnamed.displayTitle() != "Custom.name" || !unnamed.isMZ()) {
    return 91;
  }

  std::ofstream(data / "System.json") << R"({"gameTitle":"Custom MV","tileSize":48,"advanced":{}})";
  if (unnamed.open(root).hasErrors() || unnamed.isMZ() || unnamed.projectFile != root / "Game.rpgproject") {
    return 133;
  }

  if (unnamed.open(root / "Game.rpgproject").hasErrors() || unnamed.isMZ()) {
    return 134;
  }

  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test"})";
  if (state.isModified()) {
    return 70;
  }

  state.document.begin(5, editor::MapDocument::Tool::Pencil, 12);
  if (!state.isModified()) {
    return 71;
  }

  state.document.cancel();
  if (state.isModified()) {
    return 72;
  }

  state.document.begin(5, editor::MapDocument::Tool::Pencil, 12);
  state.document.commit();
  state.document.undo();
  if (state.isModified() || state.updated() != map) {
    return 3;
  }

  state.document.redo();
  if (!state.isModified()) {
    return 73;
  }

  if (state.actors.size() != 1 || !state.actors[0].occupies(1, 0)) {
    return 12;
  }

  auto& actor = state.actors.front();
  actor.x = 2;
  actor.y = 1;
  actor.through = true;
  if (actor.occupies(2, 1) || actor.order() >= rpgm::EventState{3, 2, 1}.order()) {
    return 13;
  }

  // A previous editor session or another tool may own the legacy temp path.
  const auto oldTemporary = data / "Map002.json.ore.tmp";
  std::ofstream(oldTemporary) << "keep";
  if (state.save().hasErrors() || state.isModified()) {
    return 8;
  }

  std::ifstream preserved(oldTemporary);
  std::string sentinel;
  preserved >> sentinel;
  preserved.close();
  if (sentinel != "keep") {
    return 92;
  }

  std::error_code cleanup;
  editor::fs::remove(oldTemporary, cleanup);
  map["data"][35] = 12;
  map["events"][2]["x"] = 2;
  map["events"][2]["y"] = 1;
  if (editor::readFile(file) != map) {
    return 4;
  }

  map["extra"] = "external";
  std::ofstream(file) << map;
  if (!state.save().hasErrors() || editor::readFile(file) != map) {
    return 5;
  }

  std::ofstream(file) << "{bad";
  ResourceManager::instance()->setCacheLimits({0, 0});
  ResourceManager::instance()->trimCache();
  editor::MapState resident;
  if (resident.load(project, project.maps.front()).hasErrors() || &resident.source() != &state.source() || &resident.eventRecords() != &state.eventRecords()) {
    return 94;
  }

  ResourceManager::instance()->setCacheLimits({});
  editor::MapState broken;
  if (!broken.load(project, project.maps.front(), true).hasErrors()) {
    return 9;
  }

  std::ofstream(file) << map;
  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test","startMapId":2,"startX":0,"startY":0,"partyMembers":[2]})";
  std::ofstream(data / "Actors.json") << R"([null,null,{"characterName":"Actor1","characterIndex":3}])";
  if (project.open(root).hasErrors()) {
    return 93;
  }

  if (state.load(project, project.maps.front()).hasErrors() || state.actors.size() != 2 || state.actors.front().id != 0 || !state.actors.front().occupies(0, 0) ||
      state.graphics.front().source.x < .8f || state.eventName(state.actors.front()) != "Player Start" || state.moveEvent(0, 1, 1) || !state.moveEvent(1, 2, 1) || state.save().hasErrors() ||
      editor::readFile(file) != map) {
    return 14;
  }

  auto createdEvent = editor::defaultEvent(state.nextEventId(), 0, 1);
  createdEvent["custom"] = 42;
  if (!state.editEvent(1, createdEvent) || state.nextEventId() != 3 || state.eventAt(0, 1) != 1 || state.eventRow(2) != 2 || state.editEvent(0, nullptr)) {
    return 25;
  }

  if (state.moveEvent(1, 3, 1) || !state.moveEvent(1, 1, 0) || state.eventData(1)["custom"] != 42) {
    return 26;
  }

  if (!state.editEvent(1, nullptr) || state.eventRow(1) != -1 || state.undoEvent() != 1 || state.eventAt(1, 0) != 1 || state.undoEvent() != 1 || state.eventAt(0, 1) != 1) {
    return 27;
  }

  if (!state.isModified() || state.undoEvent() != 1 || state.isModified() || state.updated() != map || state.undoEvent(true) != 1 || !state.isModified() || state.eventData(1) != createdEvent) {
    return 28;
  }

  if (!state.editEvent(3, editor::defaultEvent(3, 1, 1)) || state.canUndoEvent(true) || state.undoEvent() != 3 || state.updated()["events"].size() != 3) {
    return 29;
  }

  // A cancelled preview must not replace an existing redo branch, even
  // when a new event temporarily extends the sparse events array.
  const auto beforePreview = state.updated();
  if (!state.previewEvent(3, editor::defaultEvent(3, 0, 1)) || !state.previewEvent(3, editor::defaultEvent(3, 2, 1)) || state.undoEvent() != -1 || !state.finishEventPreview(false) ||
      state.updated() != beforePreview || state.undoEvent(true) != 3 || state.eventData(3)["x"] != 1 || state.undoEvent() != 3) {
    return 31;
  }

  auto edited = createdEvent;
  edited["pages"][0]["conditions"]["switch1Valid"] = true;
  if (!state.previewEvent(1, edited) || !state.previewEvent(1, createdEvent) || !state.finishEventPreview(true) || !state.canUndoEvent(true)) {
    return 32;
  }

  if (!state.previewEvent(1, edited) || !state.finishEventPreview(false) || state.updated() != beforePreview || !state.canUndoEvent(true)) {
    return 33;
  }

  if (!state.previewEvent(1, edited)) {
    return 34;
  }

  edited["name"] = "Accepted";
  if (!state.previewEvent(1, edited) || !state.finishEventPreview(true) || state.canUndoEvent(true) || state.undoEvent() != 1 || state.updated() != beforePreview || state.undoEvent(true) != 1 ||
      state.eventData(1) != edited || state.undoEvent() != 1) {
    return 35;
  }

  auto secondEvent = state.eventData(2);
  secondEvent.update(nlohmann::ordered_json{{"name", "Second"}});
  if (!state.previewEvent(1, edited) || !state.previewEvent(2, secondEvent) || state.finishEventPreview(false) || state.finishEventPreview(3, true) || !state.finishEventPreview(1, false) ||
      state.eventData(1) != createdEvent || state.eventData(2) != secondEvent || state.undoEvent() != -1 || !state.finishEventPreview(2, false) || state.updated() != beforePreview ||
      !state.canUndoEvent(true)) {
    return 135;
  }

  if (!state.previewEvent(1, edited) || !state.previewEvent(2, secondEvent) || !state.finishEventPreview(2, true) || !state.finishEventPreview(1, false) || state.eventData(2) != secondEvent ||
      state.canUndoEvent(true) || state.undoEvent() != 2 || state.updated() != beforePreview || state.undoEvent(true) != 2 || state.eventData(2) != secondEvent || state.undoEvent() != 2) {
    return 136;
  }

  if (!state.previewEvent(1, edited) || !state.previewEvent(2, secondEvent) || !state.finishEventPreview(2, true) || !state.finishEventPreview(1, true) || state.undoEvent() != 1 ||
      state.eventData(2) != secondEvent || state.undoEvent() != 2 || state.updated() != beforePreview || state.undoEvent(true) != 2 || state.undoEvent(true) != 1 || state.eventData(1) != edited ||
      state.undoEvent() != 1 || state.undoEvent() != 2) {
    return 137;
  }

  // Cancelling an earlier creation must not truncate a later event or strand a null tail on undo.
  const auto fourthEvent = editor::defaultEvent(4, 1, 1);
  if (!state.previewEvent(3, editor::defaultEvent(3, 0, 1)) || !state.previewEvent(4, fourthEvent) || !state.finishEventPreview(3, false) || state.eventRow(4) < 0 ||
      state.eventData(4) != fourthEvent || !state.finishEventPreview(4, true) || state.undoEvent() != 4 || state.updated() != beforePreview || state.undoEvent(true) != 4 ||
      state.eventData(4) != fourthEvent || state.undoEvent() != 4 || state.updated() != beforePreview) {
    return 138;
  }

  if (state.save().hasErrors() || state.load(project, project.maps.front()).hasErrors() || state.eventData(1) != createdEvent || state.canUndoEvent()) {
    return 30;
  }

  map["events"] = editor::Json::array({nullptr});
  std::ofstream(file) << map;
  if (state.load(project, project.maps.front(), true).hasErrors() || state.actors.size() != 1 || state.updated() != map) {
    return 15;
  }

  ProjectFiles::NewProject copy;
  copy.directory = root / "nested";
  copy.example = root;
  copy.version = "RPGMV 1.6.2";
  if (ProjectFiles::create(copy)) {
    return 16;
  }

  copy.directory = root.parent_path() / "project-copy-test";
  std::error_code error;
  for (unsigned suffix = 0; editor::fs::exists(copy.directory, error) && !error; ++suffix) {
    copy.directory = root.parent_path() / ("project-copy-test-" + std::to_string(suffix));
  }

  if (error) {
    return 17;
  }

  const auto package = root / "package.json";
  std::ofstream(package) << R"({"name":"Old Name","window":{"title":"Old"},"custom":2})";
  ProjectFiles::updatePackage(root, "Demo Title");
  const auto updatedPackage = editor::readFile(package);
  if (updatedPackage["name"] != "demo-title" || updatedPackage["window"]["title"] != "Demo Title" || updatedPackage["custom"] != 2) {
    return 93;
  }

  std::ofstream(package) << "broken";
  ProjectFiles::updatePackage(root, "Ignored");
  std::ifstream brokenPackage(package);
  brokenPackage >> sentinel;
  brokenPackage.close();
  if (sentinel != "broken") {
    return 94;
  }

  copy.gameTitle = "Demo Title";
  if (ProjectFiles::create(copy) || editor::fs::exists(copy.directory / "Game.rpgproject", error)) {
    return 95;
  }

  editor::fs::remove_all(copy.directory, error);
  editor::fs::remove(package, error);
  const auto created = ProjectFiles::create(copy);
  if (!created || !ProjectFiles::readVersion(*created) || editor::readFile(copy.directory / "data/Map002.json") != map) {
    return 18;
  }

  editor::fs::remove_all(copy.directory, error);
  state.layers[0].begin(1, editor::MapDocument::Tool::Pencil, 5888);
  state.layers[0].commit();
  if (!state.isModified() || state.updated()["data"][1] != 5888 || state.save().hasErrors() || state.load(project, project.maps.front()).hasErrors() || state.layers[0].cells()[1] != 5888) {
    return 19;
  }

  std::ofstream(file) << map;
  state.actors = {{1, 0, 0}, {2, 2, 0}};
  state.graphics.resize(2);
  state.routes.resize(2);
  auto& patrol = state.routes[0];
  patrol.type = 3;
  patrol.speed = 4;
  patrol.frequency = 5;
  patrol.repeat = true;
  patrol.route = {{3}, {15, 2}, {2}, {0}};
  state.resetMotion();
  state.tiles.flags = {16, 0, 4, 2};
  state.layers[0].reset(3, 2, {2, 1, 1, 1, 1, 1});
  if (state.canStep(0, 0, 0, 1, 0)) {
    return 20;
  }

  state.layers[0].reset(3, 2, {1, 3, 1, 1, 1, 1});
  if (state.canStep(0, 0, 0, 1, 0)) {
    return 21;
  }

  state.layers[0].reset(3, 2, {1, 1, 1, 1, 1, 1});
  if (state.canStep(0, 1, 0, 1, 0) || state.canStep(0, 0, 0, -1, 0)) {
    return 22;
  }

  for (int i = 0; i < 8; ++i) {
    state.tickPreview();
  }

  if (state.motion[0].realX != .5f || state.actors[0].x != 0) {
    return 23;
  }

  for (int i = 8; i < 34; ++i) {
    state.tickPreview();
  }

  if (state.motion[0].realX != 0 || state.actors[0].x != 0) {
    return 24;
  }

  return regionTest(root);
}
