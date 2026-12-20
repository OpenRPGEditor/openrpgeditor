#include "Editor/Project/Project.hpp"
#include "Utils/Log.hpp"
#include <iostream>
#include <thread>

namespace {
bool cacheTest(const std::filesystem::path& root) {
  namespace fs = std::filesystem;
  // One opaque red pixel.
  constexpr unsigned char png[]{0x89, 0x50, 0x4e, 0x47, 0xd, 0xa,  0x1a, 0xa,  0x0,  0x0,  0x0, 0xd, 0x49, 0x48, 0x44, 0x52, 0x0,  0x0,  0x0,  0x1,  0x0,  0x0,  0x0,  0x1,
                                0x8,  0x6,  0x0,  0x0,  0x0, 0x1f, 0x15, 0xc4, 0x89, 0x0,  0x0, 0x0, 0xd,  0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0,
                                0x1f, 0x0,  0x5,  0x0,  0x1, 0xff, 0x89, 0x99, 0x3d, 0x1d, 0x0, 0x0, 0x0,  0x0,  0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
  const auto dir = root / "img" / "enemies";
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (ec)
    return false;
  for (const auto* name : {"A.png", "B.png", "C.png"}) {
    std::ofstream out(dir / name, std::ios::binary);
    if (!out.write(reinterpret_cast<const char*>(png), sizeof(png)))
      return false;
  }
  auto& resources = *ResourceManager::instance();
  resources.setBasepath(root.string());
  resources.setCacheLimits({2, 8});
  {
    const auto a = resources.loadEnemyImage("A");
    if (a.isNull() || resources.loadImage("enemies/./A.png") != a || resources.loadImage("enemies\\A") != a)
      return false;
    const auto variant = resources.loadEnemyImage("A", -240);
    if (variant == a || variant != resources.loadEnemyImage("A", 120) || variant.isNull() || variant.rgba8()[1] != 255 || a.rgba8()[0] != 255)
      return false;
    if (resources.cacheStats().entries != 2 || resources.cacheStats().bytes != 8)
      return false;
    resources.setCacheLimits({0, 0});
    if (resources.loadEnemyImage("A") != a || resources.cacheStats().entries != 2)
      return false;
  }
  resources.trimCache();
  if (resources.cacheStats().entries)
    return false;
  resources.setCacheLimits({2, 8});
  for (const auto* name : {"A", "B", "A", "C"})
    if (resources.loadEnemyImage(name).isNull())
      return false;
  const auto before = resources.cacheStats();
  if (before.entries != 2 || resources.loadEnemyImage("A").isNull() || resources.cacheStats().hits != before.hits + 1)
    return false;
  if (resources.loadEnemyImage("B").isNull() || resources.cacheStats().misses != before.misses + 1)
    return false;
  resources.setCacheLimits({512, 4});
  if (resources.cacheStats().entries != 1)
    return false;
  resources.setCacheLimits({});
  const auto misses = resources.cacheStats().misses;
  std::array<glacier::Image, 8> handles;
  {
    std::vector<std::jthread> loaders;
    for (auto& handle : handles)
      loaders.emplace_back([&resources, &handle] { handle = resources.loadEnemyImage("C"); });
  }
  if (resources.cacheStats().misses != misses + 1 || !std::ranges::all_of(handles, [&](const auto& item) { return item == handles.front(); }))
    return false;
  fs::create_hard_link(dir / "C.png", dir / "Alias.png", ec);
  if (!ec) {
    const auto alias = resources.loadEnemyImage("Alias");
    fs::remove(dir / "Alias.png", ec);
    if (alias != handles.front())
      return false;
  }
  std::ofstream(dir / "C.png", std::ios::binary) << "bad";
  if (!resources.loadEnemyImage("C").isNull() || handles.front().isNull())
    return false;
  std::ofstream(dir / "C.png", std::ios::binary).write(reinterpret_cast<const char*>(png), sizeof(png));
  if (resources.loadEnemyImage("C").isNull())
    return false;

  const auto nested = root / "img/characters/People/Party";
  fs::create_directories(nested, ec);
  if (ec)
    return false;
  std::ofstream(nested / "!$Hero.v2.png", std::ios::binary).write(reinterpret_cast<const char*>(png), sizeof(png));
  const auto graphic = editor::EventGraphic::loadImage({{"characterName", "People/Party/!$Hero.v2"}, {"characterIndex", 6}});
  if (graphic.sheet.isNull() || !graphic.objectCharacter || graphic.source.width != 1.f / 3 || graphic.source.height != .25f)
    return false;
  if (resources.loadCharacterImage("People\\Party\\!$Hero.v2.png").isNull() || ResourceManager::characterPrefix("$Folder/Actor") != "")
    return false;
  if (!resources.loadCharacterImage("../enemies/A").isNull() || !resources.loadCharacterImage((dir / "A").generic_string()).isNull())
    return false;
  fs::create_directory_symlink(dir, nested / "outside", ec);
  if (!ec && !resources.loadCharacterImage("People/Party/outside/A").isNull())
    return false;
  return true;
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2)
    return 2;
  using namespace editor;
  if (!ResourceManager::validSheetName("ElfForest\\00_A1") || !ResourceManager::validSheetName("folder/sheet") || ResourceManager::validSheetName("../sheet") ||
      ResourceManager::validSheetName("a\\..\\sheet") || ResourceManager::validSheetName("/sheet") || ResourceManager::validSheetName("C:\\sheet"))
    return 88;
  const fs::path root = argv[1];
  if (!cacheTest(root))
    return 97;
  auto data = root / "data";
  fs::create_directories(data);
  std::ofstream(root / "Game.rpgproject") << "RPGMV 1.6.2";
  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test"})";
  std::ofstream(data / "MapInfos.json") << R"([null,{"id":2,"name":"Village"}])";
  std::ofstream(data / "Tilesets.json") << R"([null,{"name":"World","tilesetNames":["","","","","","","","",""],"flags":[]}])";
  auto file = data / "Map002.json";
  Json map = {{"width", 3}, {"height", 2}, {"tilesetId", 1}, {"data", std::vector<int>(36)}, {"extra", "preserve"}, {"events", Json::parse(R"([null,null,{"id":2,"x":1,"y":0,"pages":[]}])")}};
  std::ofstream(file) << map;
  int calls = 0;
  rpgm::setLogHook([&](rpgm::LogLevel level, std::string_view message) {
    if (level == rpgm::LogLevel::Warning && message == "Map 2")
      ++calls;
    rpgm::setLogHook({});
  });
  RPGM_WARN("Map {}", 2);
  RPGM_WARN("Map {}", 2);
  if (calls != 1)
    return 10;
  Project project;
  const auto index = readFile(data / "MapInfos.json");
  std::ofstream(data / "MapInfos.json") << R"([null,42,{},{"id":2,"name":"Village"}])";
  const auto errors = project.open(root);
  if (!errors.hasErrors() || errors.entries().size() != 2)
    return 11;
  std::ofstream(data / "MapInfos.json") << index;
  constexpr std::array records{"Weapons.json", "Armors.json", "Enemies.json", "Troops.json"};
  for (const auto* name : records)
    std::ofstream(data / name) << "[null]";
  MapState state;
  if (project.open(root / "Game.rpgproject").hasErrors() || state.load(project, project.maps.front()).hasErrors())
    return 7;
  // Opening a tab after an external edit must still use the original input.
  for (const auto* name : records) {
    const auto path = data / name;
    const auto input = project.documents->find(path);
    if (!input || input->source() != "[null]")
      return 98;
    std::ofstream(path) << "[]";
    if (project.documents->open(path) != input || project.documents->value(path) != Json::array({nullptr}))
      return 99;
  }
  if (project.displayTitle() != "Port test")
    return 89;
  std::ofstream(data / "System.json") << R"({"gameTitle":""})";
  Project unnamed;
  if (unnamed.open(root).hasErrors() || !unnamed.title.empty() || unnamed.displayTitle() != "Game")
    return 90;
  std::ofstream(root / "Custom.name.rmmzproject") << "RPGMZ 1.0.0";
  if (!project.open(root / "missing").hasErrors() || project.maps.empty() || project.projectFile != root / "Game.rpgproject")
    return 84;
  if (unnamed.open(root / "Custom.name.rmmzproject").hasErrors() || unnamed.displayTitle() != "Custom.name")
    return 91;
  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test"})";
  if (state.isModified())
    return 70;
  state.document.begin(5, MapDocument::Tool::Pencil, 12);
  if (!state.isModified())
    return 71;
  state.document.cancel();
  if (state.isModified())
    return 72;
  state.document.begin(5, MapDocument::Tool::Pencil, 12);
  state.document.commit();
  state.document.undo();
  if (state.isModified() || state.updated() != map)
    return 3;
  state.document.redo();
  if (!state.isModified())
    return 73;
  if (state.actors.size() != 1 || !state.actors[0].occupies(1, 0))
    return 12;
  auto& actor = state.actors.front();
  actor.x = 2;
  actor.y = 1;
  actor.through = true;
  if (actor.occupies(2, 1) || actor.order() >= rpgm::EventState{3, 2, 1}.order())
    return 13;
  // A previous editor session or another tool may own the legacy temp path.
  const auto oldTemporary = data / "Map002.json.ore.tmp";
  std::ofstream(oldTemporary) << "keep";
  if (state.save().hasErrors() || state.isModified())
    return 8;
  std::ifstream preserved(oldTemporary);
  std::string sentinel;
  preserved >> sentinel;
  preserved.close();
  if (sentinel != "keep")
    return 92;
  std::error_code cleanup;
  fs::remove(oldTemporary, cleanup);
  map["data"][35] = 12;
  map["events"][2]["x"] = 2;
  map["events"][2]["y"] = 1;
  if (readFile(file) != map)
    return 4;
  map["extra"] = "external";
  std::ofstream(file) << map;
  if (!state.save().hasErrors() || readFile(file) != map)
    return 5;
  std::ofstream(file) << "{bad";
  ResourceManager::instance()->setCacheLimits({0, 0});
  ResourceManager::instance()->trimCache();
  MapState resident;
  if (resident.load(project, project.maps.front()).hasErrors() || resident.source != state.source)
    return 94;
  ResourceManager::instance()->setCacheLimits({});
  MapState broken;
  if (!broken.load(project, project.maps.front(), true).hasErrors())
    return 9;
  std::ofstream(file) << map;
  std::ofstream(data / "System.json") << R"({"gameTitle":"Port test","startMapId":2,"startX":0,"startY":0,"partyMembers":[2]})";
  std::ofstream(data / "Actors.json") << R"([null,null,{"characterName":"Actor1","characterIndex":3}])";
  if (project.open(root).hasErrors())
    return 93;
  if (state.load(project, project.maps.front()).hasErrors() || state.actors.size() != 2 || state.actors.front().id != 0 || !state.actors.front().occupies(0, 0) ||
      state.graphics.front().source.x < .8f || state.eventName(state.actors.front()) != "Player Start" || state.moveEvent(0, 1, 1) || !state.moveEvent(1, 2, 1) || state.save().hasErrors() ||
      readFile(file) != map)
    return 14;
  auto createdEvent = defaultEvent(state.nextEventId(), 0, 1);
  createdEvent["custom"] = 42;
  if (!state.editEvent(1, createdEvent) || state.nextEventId() != 3 || state.eventAt(0, 1) != 1 || state.eventRow(2) != 2 || state.editEvent(0, nullptr))
    return 25;
  if (state.moveEvent(1, 3, 1) || !state.moveEvent(1, 1, 0) || state.eventData(1)["custom"] != 42)
    return 26;
  if (!state.editEvent(1, nullptr) || state.eventRow(1) != -1 || state.undoEvent() != 1 || state.eventAt(1, 0) != 1 || state.undoEvent() != 1 || state.eventAt(0, 1) != 1)
    return 27;
  if (!state.isModified() || state.undoEvent() != 1 || state.isModified() || state.updated() != map || state.undoEvent(true) != 1 || !state.isModified() || state.eventData(1) != createdEvent)
    return 28;
  if (!state.editEvent(3, defaultEvent(3, 1, 1)) || state.canUndoEvent(true) || state.undoEvent() != 3 || state.updated()["events"].size() != 3)
    return 29;
  // A cancelled preview must not replace an existing redo branch, even
  // when a new event temporarily extends the sparse events array.
  const auto beforePreview = state.updated();
  if (!state.previewEvent(3, defaultEvent(3, 0, 1)) || !state.previewEvent(3, defaultEvent(3, 2, 1)) || state.undoEvent() != -1 || !state.finishEventPreview(false) ||
      state.updated() != beforePreview || state.undoEvent(true) != 3 || state.eventData(3)["x"] != 1 || state.undoEvent() != 3)
    return 31;
  auto edited = createdEvent;
  edited["pages"][0]["conditions"]["switch1Valid"] = true;
  if (!state.previewEvent(1, edited) || !state.previewEvent(1, createdEvent) || !state.finishEventPreview(true) || !state.canUndoEvent(true))
    return 32;
  if (!state.previewEvent(1, edited) || !state.finishEventPreview(false) || state.updated() != beforePreview || !state.canUndoEvent(true))
    return 33;
  if (!state.previewEvent(1, edited))
    return 34;
  edited["name"] = "Accepted";
  if (!state.previewEvent(1, edited) || !state.finishEventPreview(true) || state.canUndoEvent(true) || state.undoEvent() != 1 || state.updated() != beforePreview || state.undoEvent(true) != 1 ||
      state.eventData(1) != edited || state.undoEvent() != 1)
    return 35;
  if (state.save().hasErrors() || state.load(project, project.maps.front()).hasErrors() || state.eventData(1) != createdEvent || state.canUndoEvent())
    return 30;
  map["events"] = Json::array({nullptr});
  std::ofstream(file) << map;
  if (state.load(project, project.maps.front(), true).hasErrors() || state.actors.size() != 1 || state.updated() != map)
    return 15;
  ProjectFiles::NewProject copy;
  copy.directory = root / "nested";
  copy.example = root;
  copy.version = "RPGMV 1.6.2";
  if (ProjectFiles::create(copy))
    return 16;
  copy.directory = root.parent_path() / "project-copy-test";
  std::error_code error;
  for (unsigned suffix = 0; fs::exists(copy.directory, error) && !error; ++suffix)
    copy.directory = root.parent_path() / ("project-copy-test-" + std::to_string(suffix));
  if (error)
    return 17;
  const auto package = root / "package.json";
  std::ofstream(package) << R"({"name":"Old Name","window":{"title":"Old"},"custom":2})";
  ProjectFiles::updatePackage(root, "Demo Title");
  const auto updatedPackage = readFile(package);
  if (updatedPackage["name"] != "demo-title" || updatedPackage["window"]["title"] != "Demo Title" || updatedPackage["custom"] != 2)
    return 93;
  std::ofstream(package) << "broken";
  ProjectFiles::updatePackage(root, "Ignored");
  std::ifstream brokenPackage(package);
  brokenPackage >> sentinel;
  brokenPackage.close();
  if (sentinel != "broken")
    return 94;
  copy.gameTitle = "Demo Title";
  if (ProjectFiles::create(copy) || fs::exists(copy.directory / "Game.rpgproject", error))
    return 95;
  fs::remove_all(copy.directory, error);
  fs::remove(package, error);
  const auto created = ProjectFiles::create(copy);
  if (!created || !ProjectFiles::readVersion(*created) || readFile(copy.directory / "data/Map002.json") != map)
    return 18;
  fs::remove_all(copy.directory, error);
  state.layers[0].begin(1, MapDocument::Tool::Pencil, 5888);
  state.layers[0].commit();
  if (!state.isModified() || state.updated()["data"][1] != 5888 || state.save().hasErrors() || state.load(project, project.maps.front()).hasErrors() || state.layers[0].cells()[1] != 5888)
    return 19;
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
  if (state.canStep(0, 0, 0, 1, 0))
    return 20;
  state.layers[0].reset(3, 2, {1, 3, 1, 1, 1, 1});
  if (state.canStep(0, 0, 0, 1, 0))
    return 21;
  state.layers[0].reset(3, 2, {1, 1, 1, 1, 1, 1});
  if (state.canStep(0, 1, 0, 1, 0) || state.canStep(0, 0, 0, -1, 0))
    return 22;
  for (int i = 0; i < 8; ++i)
    state.tickPreview();
  if (state.motion[0].realX != .5f || state.actors[0].x != 0)
    return 23;
  for (int i = 8; i < 34; ++i)
    state.tickPreview();
  if (state.motion[0].realX != 0 || state.actors[0].x != 0)
    return 24;
  return 0;
}
