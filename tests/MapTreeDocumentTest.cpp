#include "Editor/Map/MapTreeDocument.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommandDraft.hpp"
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapInfos.hpp"
#include "Database/Serializable/FileQueue.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Project/Project.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <optional>
#include <source_location>
#include <string>
#include <vector>

namespace {
using Drop = editor::MapTreeDocument::Drop;

void require(bool ok, std::source_location where = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Map tree test failed at line %u\n", where.line());
    std::exit(EXIT_FAILURE);
  }
}

editor::Json contents() {
  return {{"width", 3}, {"height", 2}, {"tilesetId", 1}, {"events", editor::Json::array({nullptr})}, {"data", std::vector<int>(36)}, {"plugin", {{"custom", 47}}}};
}

struct Fixture {
  editor::fs::path root, data, config, index, system, file;
  editor::Project project;
  editor::MapTreeDocument tree;

  explicit Fixture(bool mz = false) {
    std::error_code ec;
    root = editor::fs::temp_directory_path(ec) / std::format("ore-tree-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    data = root / "data";
    config = root / "oreconfig/config.json";
    index = data / "MapInfos.json";
    system = data / "System.json";
    file = data / "Map001.json";
    require(!ec && editor::fs::create_directories(data, ec) && editor::fs::create_directory(config.parent_path(), ec));
    std::ofstream(root / (mz ? "Game.rmmzproject" : "Game.rpgproject")) << (mz ? "RPGMZ 1.0.0" : "RPGMV 1.6.2");
    std::ofstream(system) << R"({"gameTitle":"Tree","editMapId":1,"plugin":{"id":8}})";
    std::ofstream(index)
        << R"([null,{"id":1,"order":1,"parentId":0,"name":"A","expanded":true,"scrollX":14.5,"plugin":[1,2]},null,{"id":3,"order":2,"parentId":1,"name":"B"},{"id":4,"order":3,"parentId":3,"name":"C"},{"id":5,"order":4,"parentId":0,"name":"D"}])";
    std::ofstream(config) << R"({"mapStateList":[[3,2]],"extension":{"names":["custom"]}})";
    std::ofstream(data / "Tilesets.json") << R"([null,{"name":"Outside","tilesetNames":["","","","","","","","",""],"flags":[]}])";
    for (int id : {1, 3, 4, 5}) {
      std::ofstream(data / std::format("Map{:03}.json", id)) << contents();
    }

    reopen();
  }

  void reopen() {
    require(!project.read(root).hasErrors() && tree.open(project));
  }

  ~Fixture() {
    std::error_code ec;
    editor::fs::remove_all(root, ec);
  }
};

void dragging() {
  Fixture f;
  auto& tree = f.tree;
  auto parent = [&](int id) {
    return tree.info(id)->at("parentId").get<int>();
  };

  auto order = [&](int id) {
    return tree.info(id)->at("order").get<int>();
  };

  require(!tree.canUndo() && !tree.isModified() && !tree.canMove(0, 1, Drop::Into));
  require(!tree.canMove(1, 1, Drop::Before) && !tree.canMove(1, 0, Drop::Before));
  for (auto placement : {Drop::Into, Drop::Before, Drop::After}) {
    require(!tree.canMove(1, 4, placement));
  }

  require(!tree.canMove(1, 3, Drop::After) && !tree.canMove(1, 3, Drop::Before));
  require(tree.canMove(1, 3, Drop::Into) && tree.move(1, 3, Drop::Into));
  require(parent(3) == 0 && parent(1) == 3 && parent(4) == 3 && order(3) == 1 && order(4) == 2 && order(1) == 3);
  require(tree.undo() && !tree.isModified() && parent(3) == 1 && tree.redo() && parent(3) == 0);
  require(tree.undo() && tree.move(5, 3, Drop::Before));
  require(parent(5) == 1 && order(5) == 2 && order(3) == 3 && order(4) == 4);
  require(tree.move(5, 3, Drop::After) && order(5) == 4);
  require(tree.move(3, 0, Drop::Into) && parent(3) == 0 && order(5) == 2);
  require(tree.setExpanded(1, false) && tree.setCurrent(4) && tree.save() && !tree.isModified());
  auto index = editor::readFile(f.index);
  require(index[1]["expanded"] == false && index[1]["scrollX"] == 14.5 && index[1]["plugin"] == editor::Json::array({1, 2}) && index[2].is_null());
  auto system = editor::readFile(f.system);
  require(system["editMapId"] == 4 && system["plugin"]["id"] == 8);
  require(f.project.documents->find(f.index)->value() == index && f.project.documents->find(f.system)->value() == system);
  require(tree.undo() && tree.isModified() && tree.redo() && !tree.isModified());
}

void lifecycle() {
  Fixture f;
  auto& tree = f.tree;
  require(tree.nextId() == 2 && tree.state(3) == MapStateType::LowPriority);
  require(tree.setState(1, MapStateType::WorkInProgress) && tree.undo() && tree.state(1) == MapStateType::None && tree.redo());
  require(!tree.insert(88, {{"name", "Invalid"}}, contents()) && !tree.insert(0, {{"name", "Invalid"}}, editor::Json::object()));
  int id = tree.insert(3, {{"id", 40}, {"name", "Copy"}, {"extra", 3}}, contents());
  require(id == 2 && f.project.editMapId == 2 && tree.mapModified(id) && !editor::fs::exists(f.data / "Map002.json"));
  editor::MapState canvas;
  require(tree.load(canvas, id) && canvas.entry.id == id);
  canvas.document.begin(2, editor::MapDocument::Tool::Pencil, 87);
  canvas.document.commit();
  require(canvas.regions.setName(87, "Pines") && tree.save(&canvas));
  require(!canvas.isModified() && !tree.isModified() && !tree.mapModified(id));
  require(editor::readFile(f.data / "Map002.json")["data"][32] == 87);
  require(editor::readFile(f.root / "oreconfig/Regions002.json")["regions"]["87"]["name"] == "Pines");
  require(editor::readFile(f.config)["extension"]["names"][0] == "custom");
  auto payload = *tree.map(id);
  payload["width"] = 2;
  payload["data"] = std::vector<int>(24);
  payload.erase("plugin");
  require(tree.edit(id, {{"name", "Small"}, {"id", 99}}, payload));
  require(tree.info(id)->at("extra") == 3 && tree.info(id)->at("id") == id && tree.map(id)->at("plugin")["custom"] == 47);
  require(tree.save() && tree.undo() && tree.map(id)->at("width") == 3 && tree.save());
  require(editor::readFile(f.data / "Map002.json")["width"] == 3);
  require(tree.setCurrent(3) && tree.erase(3) && !tree.info(3) && tree.state(3) == MapStateType::None);
  require(f.project.editMapId == 1 && tree.info(2)->at("parentId") == 1 && tree.info(4)->at("parentId") == 1);
  require(tree.save() && editor::readFile(f.index)[3].is_null() && editor::fs::exists(f.data / "Map003.json") && tree.nextId() == 6);
  require(tree.undo() && tree.info(3) && tree.state(3) == MapStateType::LowPriority && tree.save());
  f.reopen();
  require(tree.state(3) == MapStateType::LowPriority && tree.state(1) == MapStateType::WorkInProgress);
}

void conflicts() {
  Fixture f;
  auto& tree = f.tree;
  auto before = editor::readFile(f.index);
  auto input = f.project.documents->open(f.file);
  std::ofstream(f.file) << "{}";
  require(tree.map(1) == &input->value());
  auto next = *tree.map(1);
  next["note"] = "changed";
  require(tree.edit(1, {{"name", "Rename"}}, next) && !tree.save() && !tree.error().empty() && tree.isModified());
  require(editor::readFile(f.index) == before && editor::readFile(f.file) == editor::Json::object());
  std::ofstream(f.file) << input->source();
  std::ofstream(f.index) << "[]";
  require(!tree.save() && editor::readFile(f.file) == input->value() && tree.isModified());
  std::ofstream(f.index) << f.project.documents->find(f.index)->source();
  require(tree.setCurrent(4));
  std::ofstream(f.system) << R"({"external":true})";
  require(!tree.save() && editor::readFile(f.index) == before);
  std::ofstream(f.system) << f.project.documents->find(f.system)->source();
  require(tree.setState(4, MapStateType::LowPriority));
  std::ofstream(f.config) << "{}";
  require(!tree.save() && editor::readFile(f.config) == editor::Json::object() && editor::readFile(f.index) == before);
  f.reopen();
  require(tree.insert(0, {{"name", "Second"}}, contents()) == 2);
  std::ofstream(f.data / "Map002.json") << "{}";
  require(!tree.save() && editor::readFile(f.data / "Map002.json") == editor::Json::object() && editor::readFile(f.index) == before);
}

void typedDatabase() {
  Fixture f;
  auto& tree = f.tree;
  auto db = f.project.database = std::make_shared<Database>(f.root.string(), (f.root / "Game.rpgproject").string(), "1.6.2", false, Database::Purpose::CommandFormatting);
  db->documents = f.project.documents;
  std::ofstream(f.config) << R"({"objectLimits":{"maps":5},"mapStateList":[[3,2]]})";
  require(db->config.load(f.config));
  auto& index = db->mapInfos.emplace();
  db->system.emplace();
  require(tree.open(f.project) && tree.move(5, 3, Drop::Before));
  require(tree.nextId() == 2 && tree.nextIds(2).empty());
  require(index.map(5)->parentId() == 1 && index.map(1)->children().front() == index.map(5));
  require(tree.insert(1, {{"name", "New"}}, contents()) == 2);
  require(tree.nextId() == 0 && tree.insert(1, {{"name", "Extra"}}, contents()) == 0);
  require(index.currentMap() == index.map(2) && db->system->editMapId() == 2);
  require(tree.setExpanded(1, false) && !index.map(1)->expanded());
  require(tree.erase(2) && !index.map(2) && index.currentMap() == index.map(1));
  require(tree.undo() && index.currentMap() == index.map(2) && index.map(2)->name() == "New");
  require(tree.setState(2, MapStateType::WorkInProgress) && tree.save());
  require(db->config.mapStateList.at(2) == MapStateType::WorkInProgress && editor::readFile(f.system)["editMapId"] == 2);
  require(editor::readFile(f.config).at("objectLimits").at("maps") == 5);
  db->config.mapStateList.clear();
  require(!tree.undo() && !tree.save());
}

void commandDestinations(bool mz) {
  Fixture fixture(mz);
  auto& project = fixture.project;
  auto& tree = fixture.tree;
  for (const auto file : rpgm::files::CORE) {
    const auto path = rpgm::files::dataFile(fixture.data, file);
    std::error_code error;
    if (!editor::fs::exists(path, error)) {
      require(!error);
      std::ofstream(path) << "[null]";
    }
  }

  require(project.isMZ() == mz);
  project.database = rpgm::openDatabase(project.documents, project.projectFile, mz, nullptr);
  require(tree.open(project) && tree.setCurrent(5));
  require(!project.database->mapInfos && !project.database->mapInfosLoaded().is_empty());
  tree.reset();
  require(project.database->mapInfosLoaded().is_empty());

  require(tree.open(project) && tree.setCurrent(3));
  FileQueue::instance().wait();
  require(FileQueue::instance().snapshot().failed == 0);
  const auto& maps = project.database->mapInfos;
  require(maps && maps->map(3) != nullptr && maps->map(5) != nullptr && maps->currentMap() == maps->map(3));

  constexpr auto transfer = magic_enum::enum_integer(EventCode::Transfer_Player);
  constexpr auto vehicle = magic_enum::enum_integer(EventCode::Set_Vehicle_Location);
  for (const auto code : {transfer, vehicle}) {
    require(rpgm::EventCommandDraft::hasSettings(code) && !rpgm::EventCommandDraft::immediate(code));
  }

  for (const bool reopen : {false, true}) {
    if (reopen) {
      require(tree.setCurrent(5));
      tree.reset();
      require(project.database->mapInfosLoaded().is_empty());
      require(tree.open(project) && tree.setCurrent(3));
      require(maps && maps->currentMap() == maps->map(3));
    }

    rpgm::EventCommandDraft draft;
    draft.open(editor::Json::object());
    require(draft.select(transfer, mz));
    require(TransferPlayerCommand(std::nullopt, draft.parameters()).mapId == 3);
    const auto saved = draft.record();

    require(tree.setCurrent(5));
    require(draft.select(vehicle, mz));
    require(SetVehicleLocationCommand(std::nullopt, draft.parameters()).mapId == 5);
    const auto parkedVehicle = draft.record();
    require(draft.select(transfer, mz) && draft.record() == saved);

    draft.open(saved);
    require(draft.select(vehicle, mz) && draft.select(transfer, mz));
    require(!draft.modified() && draft.record() == saved);
    require(tree.setCurrent(3));

    draft.open(parkedVehicle);
    require(draft.select(transfer, mz) && draft.select(vehicle, mz));
    require(!draft.modified() && draft.record() == parkedVehicle);
  }
}

void viewState() {
  Fixture fixture;
  auto& tree = fixture.tree;
  require(tree.setExpanded(1, false));
  const int row = fixture.project.indexOfMap(1);
  require(row >= 0);
  auto& entry = fixture.project.maps.at(row);
  entry.scrollX = 28;
  entry.scrollY = 72;
  require(tree.edit(1, {{"name", "Renamed"}}, contents()) && tree.isModified());
  require(tree.undo() && !tree.isModified());
  require(tree.redo() && tree.isModified());
  require(tree.undo() && !tree.isModified() && tree.save());

  const auto index = editor::readFile(fixture.index);
  const auto& saved = index.at(1);
  require(saved.at("name") == "A" && saved.at("expanded") == false);
  require(saved.at("scrollX") == 28 && saved.at("scrollY") == 72);
  require(tree.edit(1, {{"plugin", 7}}, contents()) && tree.isModified());
}

void preparedHistory() {
  Fixture fixture;
  auto& tree = fixture.tree;
  editor::MapState canvas;
  require(tree.load(canvas, 1));
  const int expected = tree.nextId();
  require(expected == 2);
  std::ofstream(fixture.data / "Map002.json") << "reserved";
  require(tree.insert(1, {{"name", "Merged"}}, contents(), expected) == 0);
  require(!tree.isModified() && !tree.canUndo() && tree.info(6) == nullptr);

  const int inserted = tree.insert(1, {{"name", "Merged"}}, contents(), 6);
  require(inserted == 6 && tree.wouldRemove(inserted, false));
  require(tree.undo(&canvas) && canvas.entry.id == 1 && tree.info(inserted) == nullptr);
  require(tree.redo(&canvas) && canvas.entry.id == inserted);
  require(tree.erase(inserted, &canvas) && canvas.entry.id == 1);
  require(tree.undo(&canvas) && tree.wouldRemove(inserted, true));
}

void batchHistory() {
  Fixture fixture;
  auto& tree = fixture.tree;
  editor::MapState canvas;
  require(tree.load(canvas, 1));
  require(tree.nextIds(0).empty() && tree.nextIds(2) == std::vector<int>{2, 6});
  using Insertion = editor::MapTreeDocument::Insertion;
  const Insertion west{.id = 2, .info = {{"name", "West"}}, .map = contents()};
  Insertion east{.id = 6, .info = {{"name", "East"}}, .map = contents()};
  require(!tree.insertBatch(1, {}) && !tree.insertBatch(99, {west, east}));
  require(!tree.insertBatch(1, {west, west}));
  auto invalid = east;
  invalid.map.at("data") = nullptr;
  require(!tree.insertBatch(1, {west, invalid}));
  invalid = east;
  invalid.id = 0;
  require(!tree.insertBatch(1, {west, invalid}));
  std::ofstream(fixture.data / "Map006.json") << "reserved";
  require(!tree.insertBatch(1, {west, east}));
  require(!tree.canUndo() && !tree.isModified() && tree.info(2) == nullptr && tree.nextIds(2) == std::vector<int>{2, 7});

  editor::RegionDefinitions regions;
  require(!tree.prepareRegions(regions, 0) && tree.prepareRegions(regions, 7) && regions.writable());
  east.id = 7;
  east.map.at("data").at(0) = 88;
  require(tree.insertBatch(1, {west, east}));
  require(tree.isModified() && fixture.project.editMapId == 1 && tree.wouldRemove(2, false) && tree.wouldRemove(7, false));
  require(tree.info(2)->at("parentId") == 1 && tree.info(7)->at("parentId") == 1 && tree.info(2)->at("order") < tree.info(7)->at("order"));
  require(*tree.map(1) == contents() && *tree.map(2) == west.map && *tree.map(7) == east.map);
  require(tree.undo(&canvas) && canvas.entry.id == 1 && !tree.canUndo() && !tree.isModified() && tree.info(2) == nullptr && tree.info(7) == nullptr);
  require(tree.redo(&canvas) && canvas.entry.id == 1 && tree.info(2) != nullptr && tree.info(7) != nullptr);
  require(tree.save() && !tree.isModified());
  fixture.reopen();
  require(fixture.project.editMapId == 1 && *tree.map(1) == contents() && *tree.map(2) == west.map && *tree.map(7) == east.map);
}

void unavailableHistoryTarget() {
  Fixture fixture;
  auto& tree = fixture.tree;
  editor::MapState canvas;
  require(tree.load(canvas, 1));
  require(tree.setCurrent(4) && tree.move(5, 1, Drop::Into) && tree.setCurrent(1));
  std::ofstream(fixture.data / "Map004.json") << "{}";
  require(!tree.undo(&canvas) && tree.canUndo() && !tree.canRedo());
  require(canvas.entry.id == 1 && fixture.project.editMapId == 1);
  require(tree.info(5)->at("parentId") == 1);
}

void reloadEdits() {
  Fixture fixture;
  auto& tree = fixture.tree;
  editor::MapState canvas;
  require(tree.load(canvas, 1));
  auto edited = contents();
  edited.at("data").at(0) = 41;
  require(tree.edit(1, editor::Json::object(), edited));
  require(tree.move(4, 5, Drop::Into));
  std::ofstream(fixture.file) << "{}";
  require(!tree.reload(canvas, canvas) && tree.map(1)->at("data").at(0) == 41);
  edited.at("data").at(0) = 57;
  std::ofstream(fixture.file) << edited;
  require(tree.reload(canvas, canvas) && canvas.source() == edited && !tree.mapModified(1));
  require(tree.undo(&canvas) && canvas.source() == edited && !tree.mapModified(1));
  require(tree.redo(&canvas) && canvas.source() == edited && !tree.mapModified(1));
}

void parkedRegions() {
  Fixture fixture;
  auto& tree = fixture.tree;
  editor::MapState canvas;
  editor::RegionDefinitions inactive;
  const auto folder = fixture.config.parent_path();
  const auto file = folder / "Regions004.json";
  const char* const original = R"({"mapId":4,"regions":{},"plugin":43})";
  std::ofstream(file) << original;
  require(tree.load(canvas, 1) && tree.loadRegions(inactive, 4));
  require(canvas.regions.setName(7, "Pines") && inactive.setName(7, "Cliff"));
  require(!tree.save(&canvas, {{1, &inactive}}));
  std::ofstream(file) << R"({"external":43})";
  require(!tree.save(&canvas, {{4, &inactive}}));
  require(!editor::fs::exists(folder / "Regions001.json") && editor::readFile(file).at("external") == 43);
  require(canvas.regions.isModified() && inactive.isModified());
  std::ofstream(file) << original;
  require(tree.save(&canvas, {{4, &inactive}}));
  require(!canvas.regions.isModified() && !inactive.isModified());
  require(editor::readFile(folder / "Regions001.json").at("regions").at("7").at("name") == "Pines");
  require(editor::readFile(file).at("regions").at("7").at("name") == "Cliff" && editor::readFile(file).at("plugin") == 43);
}

void regionMapConflicts() {
  Fixture fixture;
  auto& tree = fixture.tree;
  editor::MapState canvas;
  editor::RegionDefinitions inactive;
  const auto folder = fixture.config.parent_path();
  const auto other = fixture.data / rpgm::files::mapName(4);
  const auto activeRegions = folder / "Regions001.json";
  const auto parkedRegions = folder / "Regions004.json";
  require(tree.load(canvas, 1) && tree.loadRegions(inactive, 4));
  require(canvas.regions.setName(2, "River") && inactive.setName(3, "Forest"));
  const auto before = editor::readFile(fixture.index);
  require(tree.setExpanded(1, false));

  auto replacement = contents();
  replacement.at("data").at(30) = 12;
  std::ofstream(other) << replacement;
  require(!tree.save(&canvas, {{4, &inactive}}));
  require(editor::readFile(fixture.index) == before && editor::readFile(other) == replacement);
  require(!editor::fs::exists(activeRegions) && !editor::fs::exists(parkedRegions));
  require(canvas.regions.isModified() && inactive.isModified());

  std::ofstream(other) << contents();
  require(editor::fs::remove(fixture.file));
  require(!tree.save(&canvas, {{4, &inactive}}));
  require(!editor::fs::exists(activeRegions) && !editor::fs::exists(parkedRegions));
  require(canvas.regions.isModified() && inactive.isModified());

  std::ofstream(fixture.file) << contents();
  require(tree.save(&canvas, {{4, &inactive}}));
  require(!canvas.regions.isModified() && !inactive.isModified());
  require(editor::readFile(activeRegions).at("regions").at("2").at("name") == "River");
  require(editor::readFile(parkedRegions).at("regions").at("3").at("name") == "Forest");
}

void canvasConflicts() {
  Fixture fixture;
  editor::MapState canvas;
  require(fixture.tree.load(canvas, 1));
  const auto original = contents();
  const auto& documents = fixture.project.documents;
  canvas.document.begin(0, editor::MapDocument::Tool::Pencil, 5);
  canvas.document.commit();

  // A newer resident map cannot be overwritten even when the disk still
  // contains the old canvas input.
  const auto input = documents->find(fixture.file);
  auto newer = original;
  newer.at("plugin").at("custom") = 99;
  const auto published = std::make_shared<rpgm::JsonTransaction>(newer, newer.dump());
  documents->publish(fixture.file, published);
  require(canvas.save().hasErrors() && canvas.isModified());
  require(editor::readFile(fixture.file) == original && documents->find(fixture.file) == published);

  // Reformatting alone has always been safe for standalone canvas saves.
  documents->publish(fixture.file, input);
  std::ofstream(fixture.file) << original.dump(2);
  const auto changed = canvas.updated();
  require(!canvas.save().hasErrors() && !canvas.isModified());
  require(editor::readFile(fixture.file) == changed && documents->find(fixture.file)->value() == changed);

  editor::MapState draft;
  require(!draft.load(fixture.project, canvas.entry, false, &original).hasErrors());
  require(draft.save().hasErrors() && editor::readFile(fixture.file) == changed);
  require(canvas.regions.setName(5, "Pass"));
  std::ofstream(fixture.file) << "{broken";
  require(canvas.save().hasErrors() && canvas.regions.isModified());
  require(!editor::fs::exists(fixture.config.parent_path() / "Regions001.json"));
}

void largeMapIds() {
  Fixture fixture;
  auto index = editor::Json::array({nullptr});
  for (int id = 1; id < 1000; ++id) {
    index.push_back(editor::MapOperations::info(id, 0, id, std::to_string(id)));
  }

  std::ofstream(fixture.index) << index;
  fixture.reopen();
  auto& tree = fixture.tree;
  require(tree.nextId() == 1000);
  const auto parent = tree.insert(1, {{"name", "Upper floor"}}, contents());
  require(parent == 1000);

  std::ofstream(fixture.data / "Map1001.json") << "reserved";
  std::ofstream(fixture.config.parent_path() / "Regions1002.json") << "{}";
  require(tree.nextId() == 1003);
  const auto info = editor::MapOperations::info(1003, parent, 1001, "Stairs");
  const auto pasted = editor::MapOperations::pasted(editor::MapOperations::clipboard(contents(), info));
  require(pasted && pasted->info == info && tree.insert(parent, pasted->info, pasted->map) == 1003);
  require(tree.undo() && tree.info(1003) == nullptr && tree.redo() && tree.save());
  fixture.reopen();
  require(tree.info(1003) != nullptr && tree.info(1003)->at("parentId") == parent);
  require(editor::readFile(fixture.data / "Map1000.json") == contents());
  require(editor::readFile(fixture.data / "Map1003.json") == contents());
  require(tree.nextId() == 1004);
}

void sparse() {
  Fixture f;
  std::ofstream(f.index) << R"([null,{"id":3,"name":"Three","extra":55},{"id":1,"name":"One"}])";
  f.reopen();
  require(f.tree.info(3) && f.tree.save() && editor::readFile(f.index).size() == 3);
  require(f.tree.move(3, 1, Drop::Into) && f.tree.save());
  auto index = editor::readFile(f.index);
  require(index[2].is_null() && index[3]["extra"] == 55 && index[3]["parentId"] == 1);
}

void malformed() {
  Fixture f;
  const auto huge = editor::Json::array({nullptr, {{"id", std::numeric_limits<int>::max()}, {"name", "Too sparse"}}});
  f.project.documents->publish(f.index, std::make_shared<rpgm::JsonTransaction>(huge, huge.dump()));
  require(!f.tree.open(f.project));

  for (int parent : {1, 4, 19}) {
    auto index = editor::readFile(f.index);
    index[1]["parentId"] = parent;
    std::ofstream(f.index) << index;
    f.project.documents->publish(f.index, rpgm::DatabaseDocuments::read(f.index));
    require(!f.tree.open(f.project) && !f.tree.erase(1) && !f.tree.canMove(1, 3, Drop::Into));
  }
}

void overlapping() {
  Fixture f;
  auto& tree = f.tree;
  editor::MapState canvas;
  require(tree.load(canvas, 1));
  canvas.document.begin(3, editor::MapDocument::Tool::Pencil, 47);
  canvas.document.commit();
  auto map = *tree.map(1);
  map["note"] = "Updated";
  require(tree.edit(1, {{"name", "Village"}}, map));
  require(tree.capture(canvas) && tree.capture(canvas) && tree.save(&canvas));
  require(canvas.entry.name == "Village" && canvas.source().at("note") == "Updated" && canvas.source().at("data").at(33) == 47 && !canvas.isModified());
  canvas.document.begin(3, editor::MapDocument::Tool::Pencil, 88);
  canvas.document.commit();
  map = *tree.map(1);
  map["data"][33] = 56;
  require(tree.edit(1, editor::Json::object(), map) && !tree.save(&canvas) && canvas.isModified() && editor::readFile(f.file)["data"][33] == 47);
}

void canvasEdits() {
  Fixture f;
  auto& tree = f.tree;
  editor::MapState canvas;
  require(tree.load(canvas, 1));
  canvas.document.begin(3, editor::MapDocument::Tool::Pencil, 45);
  canvas.document.commit();
  require(tree.capture(canvas) && tree.map(1)->at("data")[33] == 45 && tree.isModified());
  require(tree.load(canvas, 1) && canvas.document.cells()[3] == 45);
  require(tree.save(&canvas) && tree.undo() && tree.map(1)->at("data")[33] == 0 && tree.isModified());
  require(tree.save() && editor::readFile(f.file)["data"][33] == 0);
  require(tree.redo() && tree.load(canvas, 1) && canvas.document.cells()[3] == 45);
  auto system = editor::readFile(f.system);
  system["unrelated"] = 7;
  std::ofstream(f.system) << system;
  f.project.documents->publish(f.system, rpgm::DatabaseDocuments::read(f.system));
  require(tree.setCurrent(5) && tree.save() && editor::readFile(f.system)["unrelated"] == 7);
}
} // namespace

int main() {
  viewState();
  preparedHistory();
  batchHistory();
  unavailableHistoryTarget();
  reloadEdits();
  parkedRegions();
  regionMapConflicts();
  canvasConflicts();
  largeMapIds();
  sparse();
  malformed();
  typedDatabase();
  commandDestinations(false);
  commandDestinations(true);
  overlapping();
  dragging();
  lifecycle();
  conflicts();
  canvasEdits();
}
