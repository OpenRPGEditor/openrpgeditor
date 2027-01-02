#include "Editor/Map/MapWorkspace.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapPlanes.hpp"
#include "Database/TilePainter.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/Map/EventMotion.hpp"
#include "Editor/Map/MapBrowser.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapPresetPreview.hpp"
#include "Editor/Map/MapSampleDialog.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/MergeMapsDialog.hpp"
#include "Editor/Map/TilesetUsage.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "Utils/AtomicFile.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace files = rpgm::files;
namespace fs = std::filesystem;
namespace render = glacier::render;
using editor::Json;
using editor::MapOperations;
using Action = editor::MapBrowser::Action;
using enum render::InputEventType;
constexpr glacier::Rect VIEWPORT{.x = 0, .y = 0, .width = 1200, .height = 800};

void require(bool ok, const std::source_location where = std::source_location::current()) {
  if (!ok) {
    std::println(stderr, "Map workspace failed at line {}", where.line());
    std::exit(EXIT_FAILURE); // NOLINT(concurrency-mt-unsafe) Terminate this test process on failure.
  }
}

void writeData(const fs::path& file, const Json& value) {
  require(rpgm::writeFileAtomic(file, value.dump()));
}

Json readData(const fs::path& file) {
  const auto input = rpgm::DatabaseDocuments::read(file);
  require(input != nullptr);
  return input->value();
}

Json mapData(int id) {
  Json map = MapOperations::create(6, 5);
  map.at("data").at(0) = id;
  map.at("data").at(150) = 7;
  map.at("data").at(120) = 0x10003;
  map.at("encounterList") = Json::array({{{"troopId", id}, {"weight", 10}, {"regionSet", {7}}}});
  map.emplace("plugin", Json{{"keep", true}});

  if (id == 1) {
    const auto transfer = [](int destination) {
      return Json{{"code", magic_enum::enum_integer(EventCode::Transfer_Player)}, {"indent", 0}, {"parameters", {0, destination, 2, 1, 0, 0}}, {"plugin", "retain"}};
    };
    Json commands = Json::array({transfer(1), transfer(4)});
    Json page{{"list", std::move(commands)}};
    Json event{{"id", 1}, {"name", "Gate"}, {"x", 1}, {"y", 2}, {"pages", Json::array({page})}};
    map.at("events") = Json::array({nullptr, event});
  }

  return map;
}

enum class Marker : std::uint8_t {
  None,
  MV,
  MZ,
};

struct Fixture {
  render::Renderer& renderer;
  fs::path root;
  fs::path data;
  fs::path regions;
  editor::Project project;
  editor::MapState canvas;
  editor::MapBrowser browser{project};
  editor::MapWorkspace workspace{project, canvas, browser};
  editor::MapTreeDocument& tree = workspace.document();
  int selected{};
  int replacements{};
  int failures{};

  explicit Fixture(render::Renderer& renderer, bool withExchange = false, bool sameEncounters = false, Marker marker = Marker::None)
  : renderer(renderer) {
    std::error_code error;
    root = fs::temp_directory_path(error) / std::format("ore-map-workspace-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    data = root / "data";
    regions = root / "oreconfig";
    require(!error && fs::create_directories(data, error) && fs::create_directory(regions, error));
    writeData(data / files::SYSTEM, {{"gameTitle", "Workspace"}, {"editMapId", 1}, {"startMapId", 7}, {"tileSize", 16}});
    writeData(data / files::TILESETS, Json::array({nullptr, {{"id", 1}, {"name", "World"}, {"tilesetNames", std::vector<std::string>(9)}}}));
    writeData(regions / "config.json", {{"mapStateList", Json::array()}});
    writeData(regions / "Regions004.json", {{"mapId", 4}, {"regions", Json::object()}, {"plugin", 43}});
    Json index = Json::array_t(10, nullptr);
    index.at(1) = MapOperations::info(1, 0, 1, "West");
    index.at(4) = MapOperations::info(4, 0, 2, "East");
    index.at(7) = MapOperations::info(7, 0, 3, "Start");
    index.at(9) = MapOperations::info(9, 0, 4, "Unavailable");
    writeData(data / files::MAP_INFOS, index);
    writeData(data / files::mapName(1), mapData(1));
    auto east = mapData(4);
    if (sameEncounters) {
      east.at("encounterList") = mapData(1).at("encounterList");
    }

    if (withExchange) {
      const Json exchange{{"code", magic_enum::enum_integer(EventCode::Set_Event_Location)}, {"indent", 0}, {"parameters", {3, 2, 1, 0, 0}}};
      auto gate = mapData(1).at("events").at(1);
      gate.at("id") = 3;
      gate.at("pages").front().at("list") = Json::array({exchange});
      east.at("events") = Json::array({nullptr, nullptr, nullptr, gate});
    }

    writeData(data / files::mapName(4), east);
    writeData(data / files::mapName(7), mapData(7));
    writeData(data / files::mapName(9), Json::object());
    if (marker != Marker::None) {
      const bool mz = marker == Marker::MZ;
      require(rpgm::writeFileAtomic(root / (mz ? "Game.rmmzproject" : "Game.rpgproject"), mz ? "RPGMZ 1.0.0" : "RPGMV 1.6.2"));
    }

    require(!project.open(root).hasErrors());
    // Without a marker the tileSize field identifies this fixture as MZ.
    require(project.isMZ() == (marker != Marker::MV));
    require(!canvas.load(project, project.maps.front()).hasErrors());
    browser.widget().setGeometry({.x = 0, .y = 0, .width = 360, .height = 530});

    workspace.center = [] {
      return glacier::Vec2{.x = 12, .y = 16};
    };
    workspace.beforeMapChange = [this] {
      ++replacements;
    };

    workspace.mapChanged = [this](int index, bool) {
      selected = index;
      require(project.maps.at(index).id == canvas.entry.id && project.editMapId == canvas.entry.id);
    };

    workspace.failed.connect([this](const std::string& detail) {
      require(!detail.empty());
      ++failures;
    });

    require(workspace.open() && !workspace.isModified());
    require(project.extensionsEnabled && canvas.regions.writable());
  }

  Fixture(const Fixture&) = delete;
  Fixture(Fixture&&) = delete;
  Fixture& operator=(const Fixture&) = delete;
  Fixture& operator=(Fixture&&) = delete;

  ~Fixture() {
    workspace.reset();
    std::error_code error;
    fs::remove_all(root, error);
  }

  void send(const render::InputEvent& event) {
    workspace.layout(VIEWPORT);
    workspace.handle(renderer, event, VIEWPORT);
    workspace.layout(VIEWPORT);
  }

  glacier::Widget* control(const char* id) {
    workspace.layout(VIEWPORT);
    const auto* dialog = workspace.activeDialog();
    require(dialog != nullptr);

    for (const auto& child : dialog->children()) {
      if (const auto* form = dynamic_cast<glacier::JsonLayout*>(child.get())) {
        if (auto* widget = form->widget(id)) {
          return widget;
        }
      }
    }

    require(false);
    return nullptr;
  }

  void press(const char* id) {
    const auto* button = dynamic_cast<glacier::PushButton*>(control(id));
    require(button != nullptr && button->isEnabled());
    const auto point = glacier::util::rectCenter(button->geometry());

    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      send({.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  }
};

void tilesetReferences(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& project = fixture.project;
  auto& canvas = fixture.canvas;
  auto& tree = fixture.tree;
  const auto& data = fixture.data;
  const Json command{{"code", magic_enum::enum_integer(EventCode::Change_Tileset)}, {"indent", 0}, {"parameters", {8}}};
  const Json page{{"list", Json::array({command})}};
  Json common = Json::array({nullptr});
  Json troops = Json::array({nullptr});
  writeData(data / files::COMMON_EVENTS, common);
  writeData(data / files::TROOPS, troops);
  const auto staged = [&](std::string_view file, Json&) -> const Json* {
    if (file == files::COMMON_EVENTS && common.size() > 1) {
      return &common;
    }

    return file == files::TROOPS && troops.size() > 1 ? &troops : nullptr;
  };

  editor::TilesetUsage usage(project, canvas, tree, staged);
  const auto check = [&](int limit) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    for (;;) {
      if (auto result = usage.check(limit)) {
        return *result;
      }

      require(std::chrono::steady_clock::now() < deadline);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  };

  require(!usage.check(1));
  usage.cancel();
  require(check(1).contains(files::mapName(9)));
  auto unopened = mapData(9);
  unopened.at("tilesetId") = 7;
  writeData(data / files::mapName(9), unopened);
  require(check(6).contains(files::mapName(9)) && check(7).empty());
  require(!project.documents->find(data / files::mapName(9)) && !fixture.workspace.isModified());

  // An unopened map can change between two requests without a publish.
  unopened.at("tilesetId") = 9;
  writeData(data / files::mapName(9), unopened);
  require(check(7).contains(files::mapName(9)));
  unopened.at("tilesetId") = 7;
  writeData(data / files::mapName(9), unopened);
  require(check(7).empty());

  auto event = canvas.eventData(1);
  event.at("pages").at(0).at("list").push_back(command);
  require(canvas.editEvent(1, event));
  require(check(7).contains(files::mapName(1)) && canvas.isModified());
  require(canvas.undoEvent() == 1 && check(7).empty());

  auto pending = *tree.map(4);
  pending.at("tilesetId") = 9;
  require(tree.edit(4, Json::object(), pending));
  require(check(8).contains(files::mapName(4)) && tree.mapModified(4));
  require(tree.undo() && check(7).empty());

  common.push_back(page);
  require(check(7).contains(files::COMMON_EVENTS));
  common.erase(1);
  troops.push_back({{"pages", Json::array({page})}});
  require(check(7).contains(files::TROOPS));
  troops.erase(1);

  // A newly published map supersedes the earlier background snapshot.
  auto replacement = mapData(1);
  replacement.at("events").at(1).at("pages") = Json::array({page});
  writeData(data / files::mapName(9), replacement);
  project.documents->publish(data / files::mapName(9), rpgm::DatabaseDocuments::read(data / files::mapName(9)));
  require(check(7).contains(files::mapName(9)) && check(8).empty());
  // A published map and index must still match the files on disk.
  writeData(data / files::mapName(9), unopened);
  require(check(8).contains(files::mapName(9)));
  writeData(data / files::mapName(9), replacement);
  const auto index = data / files::MAP_INFOS;
  const auto original = readData(index);
  writeData(index, Json::array({nullptr}));
  require(check(8).contains(files::MAP_INFOS));
  writeData(index, original);
  require(check(8).empty());
  // Keep ID 9 at slot 2. There is no Map002 in this project.
  writeData(index, Json::array({nullptr, original.at(1), original.at(9), original.at(4), original.at(7)}));
  project.documents->publish(index, rpgm::DatabaseDocuments::read(index));
  require(check(7).contains(files::mapName(9)) && check(8).empty());
  require(!tree.isModified() && !canvas.isModified());
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
  require(!check(8).empty());
}

void importEvents(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  const auto file = fixture.data / files::mapName(1);
  const auto original = readData(file);
  const auto before = canvas.updatedEvents();
  auto after = before;
  auto event = after.at(1);
  event.at("id") = 2;
  event.at("name") = "Bell";
  event.at("x") = 3;
  after.push_back(event);
  require(!workspace.replaceEvents(4, before, after));
  auto stale = before;
  stale.at(1).at("name") = "Outdated";
  require(!workspace.replaceEvents(1, stale, after));
  require(!workspace.isModified() && !workspace.canUndo() && canvas.updatedEvents() == before);
  require(workspace.replaceEvents(1, before, after) && canvas.updatedEvents() == after && canvas.eventRow(2) >= 0);
  require(workspace.canUndo() && canvas.source().at("plugin") == original.at("plugin") && canvas.source().at("data") == original.at("data"));
  require(!workspace.replaceEvents(1, before, after) && readData(file) == original);
  require(workspace.undo() && canvas.updatedEvents() == before && canvas.eventRow(2) < 0);
  require(workspace.redo() && canvas.updatedEvents() == after && readData(file) == original);

  canvas.routes.front().attachment = {.target = 2, .source = 1, .axis = editor::EventAttachment::Axis::Horizontal};
  canvas.refreshAttachments();
  const auto checkLink = [&](std::size_t source, std::size_t target) {
    require(canvas.attachments.size() == 1);
    require(canvas.attachments.front().source == source && canvas.attachments.front().target == target);
  };

  checkLink(0, 1);
  const auto systemFile = fixture.data / files::SYSTEM;
  auto system = fixture.project.documents->value(systemFile);
  const auto setStart = [&](int mapId) {
    system.update({{"startMapId", mapId}, {"startX", 0}, {"startY", 0}});
    fixture.project.documents->publish(systemFile, std::make_shared<rpgm::JsonTransaction>(system, system.dump()));
    require(canvas.refreshPlayer(fixture.project));
  };

  canvas.motion.back().realX = 1.25F;
  setStart(1);
  checkLink(1, 2);
  setStart(4);
  checkLink(0, 1);
  require(canvas.motion.back().realX == 1.25F && canvas.updatedEvents() == after);
}

void startReferences(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  const auto& tree = fixture.tree;
  Json draft = {{"startMapId", 1}, {"ship", {{"startMapId", 4}}}};
  workspace.stagedSystem = [&] {
    return &draft;
  };
  require(!workspace.request(Action::Delete, 1) && !workspace.request(Action::Delete, 4));
  require(!workspace.request(Action::Delete, 7) && !workspace.isModified());
  draft.clear();
  require(workspace.request(Action::Delete, 4));
  draft.emplace("boat", Json{{"startMapId", 4}});
  fixture.send({.type = KeyEnter});
  require(!workspace.isOpen() && tree.info(4) != nullptr && !tree.isModified());
  draft.clear();

  require(workspace.request(Action::Copy, 1) && workspace.request(Action::Paste, 4));
  require(tree.wouldRemove(2, false) && !tree.wouldRemove(4, false));
  draft.emplace("airship", Json{{"startMapId", 2}});
  require(!workspace.undo() && tree.info(2) != nullptr && workspace.canUndo());
  draft.clear();
  require(workspace.undo() && tree.info(2) == nullptr && workspace.redo());
  require(workspace.request(Action::Delete, 2));
  fixture.send({.type = KeyEnter});
  require(tree.info(2) == nullptr && workspace.undo() && tree.wouldRemove(2, true));
  draft.emplace("startMapId", 2);
  require(!workspace.redo() && tree.info(2) != nullptr && workspace.canRedo());
  draft.clear();
  require(workspace.redo() && tree.info(2) == nullptr);
}

void playerMarker(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& project = fixture.project;
  auto& canvas = fixture.canvas;
  const auto file = fixture.data / files::SYSTEM;
  auto system = project.documents->value(file);
  const auto refresh = [&](int id, int column, int row) {
    system.at("startMapId") = id;
    system.update({{"startX", column}, {"startY", row}});
    project.documents->publish(file, std::make_shared<rpgm::JsonTransaction>(system, system.dump()));
    return canvas.refreshPlayer(project);
  };

  require(canvas.actors.size() == 1 && canvas.eventRow(1) == 0 && !canvas.isModified());
  require(refresh(1, 0, 2) && canvas.actors.front().occupies(0, 2) && !canvas.isModified());
  require(canvas.eventRow(1) == 1 && !refresh(1, 0, 2));
  canvas.layers.at(1).applyStroke({{2, 33}}, "Layer");
  require(canvas.regions.setName(7, "Water") && canvas.moveEvent(1, 3, 4));
  const auto changed = canvas.updated();
  canvas.motion.at(1).realX = 2.75F;
  require(refresh(1, 4, 1));
  require(canvas.actors.front().occupies(4, 1) && canvas.motion.front().x == 4 && canvas.motion.at(1).realX == 2.75F);
  require(refresh(4, 1, 2) && canvas.eventRow(1) == 0 && canvas.motion.front().realX == 2.75F);
  require(canvas.actors.size() == 1 && canvas.routes.size() == 1 && canvas.graphics.size() == 1 && canvas.motion.size() == 1);
  require(canvas.updated() == changed && canvas.regions.name(7) == "Water" && canvas.layers.at(1).canUndo());
  require(canvas.undoEvent() == 1 && canvas.eventAt(1, 2) == 0);
  canvas.layers.at(1).undo();
  require(canvas.updated() == canvas.source() && canvas.regions.canUndo());
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(fixture.data);
  require(!refresh(1, 2, 3) && canvas.eventRow(1) == 0);
}

void mismatchedLayers(render::Renderer& renderer) {
  for (const auto& [columns, rows] : {std::pair{5, 5}, std::pair{7, 5}, std::pair{5, 6}}) {
    Fixture fixture(renderer);
    auto& canvas = fixture.canvas;
    const auto original = fixture.project.documents->find(canvas.path);
    auto& layer = canvas.layers.front();
    layer.reset(columns, rows, editor::MapDocument::Layer(static_cast<std::size_t>(columns) * rows));
    layer.applyStroke({{layer.count - 1, 23}}, "Paint");
    require(canvas.regions.setName(7, "North"));
    std::string error;
    require(!editor::MapPresetPreview::create(fixture.project, fixture.tree, canvas.entry.id, error, &canvas) && !error.empty());
    require(canvas.updated().is_null() && !fixture.workspace.save() && canvas.save().hasErrors());
    require(canvas.isModified() && canvas.regions.isModified() && !fixture.workspace.canUndo());
    require(!fs::exists(fixture.regions / "Regions001.json"));
    require(fixture.project.documents->find(canvas.path) == original && readData(canvas.path) == mapData(1));
  }
}

void writeMapPlanes() {
  auto map = mapData(1);
  const auto original = map;
  const auto width = map.at("width").get<int>();
  const auto height = map.at("height").get<int>();
  const auto count = static_cast<std::size_t>(width) * height;
  const editor::MapDocument::Layer values(count, 7);
  rpgm::mapData::PlaneViews planes{};
  planes.fill({.width = width, .height = height, .cells = values});
  planes.back().cells = {};
  require(!rpgm::mapData::writePlanes(map, planes) && map == original);

  planes.back().cells = values;
  auto& data = map.at("data");
  const auto shadow = TilePainter::skShadowLayer * count;
  data.at(shadow) = std::numeric_limits<std::int32_t>::min();
  data.at(shadow + 1) = 0x10003;
  require(rpgm::mapData::writePlanes(map, planes));
  require(data.at(shadow) == std::numeric_limits<std::int32_t>::min() + values.front());
  require(data.at(shadow + 1) == 0x10007 && data.front() == values.front() && data.back() == values.front());
}

void directEventPositions(render::Renderer& renderer) {
  for (const bool useWorkspace : {false, true}) {
    Fixture fixture(renderer);
    auto& canvas = fixture.canvas;
    const auto save = [&] {
      return useWorkspace ? fixture.workspace.save() : !canvas.save().hasErrors();
    };

    auto& actor = canvas.actors.at(canvas.eventRow(1));
    actor.x = 4;
    actor.y = 3;
    require(canvas.isModified() && canvas.mapDataModified());
    actor.x = 1;
    actor.y = 2;
    require(!canvas.isModified());

    actor.x = 4;
    actor.y = 3;
    require(save() && !canvas.isModified());
    const auto saved = fixture.project.documents->find(canvas.path);
    require(saved != nullptr && saved->value() == canvas.updated() && readData(canvas.path) == saved->value());
    const auto& event = saved->value().at("events").at(1);
    require(event.at("x") == 4 && event.at("y") == 3);
    canvas.actors.at(canvas.eventRow(1)).x = 5;
    require(canvas.regions.setName(7, "North") && save() && !canvas.isModified());
    const auto moved = fixture.project.documents->find(canvas.path);
    require(moved != nullptr && moved->value() == canvas.updated() && moved->value().at("events").at(1).at("x") == 5);
    require(canvas.regions.setName(7, "East") && save() && !canvas.isModified());
    require(fixture.project.documents->find(canvas.path) == moved);
    require(readData(fixture.regions / "Regions001.json").at("regions").at("7").at("name") == "East");

    editor::Project reopened;
    require(!reopened.open(fixture.root).hasErrors());
    editor::MapState loaded;
    require(!loaded.load(reopened, reopened.maps.front()).hasErrors());
    require(!loaded.isModified() && loaded.updated() == moved->value() && loaded.regions.name(7) == "East");

    auto external = moved->value();
    external.at("plugin").at("keep") = false;
    writeData(canvas.path, external);
    require(canvas.regions.setName(7, "South") && !save() && canvas.regions.isModified());
    require(readData(canvas.path) == external);
    require(readData(fixture.regions / "Regions001.json").at("regions").at("7").at("name") == "East");
  }
}

void regionHistory(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  auto& tree = fixture.tree;
  const auto original = fixture.project.documents->find(canvas.path);
  require(original != nullptr && tree.move(4, 1, editor::MapTreeDocument::Drop::Into));
  fixture.browser.changed.emit();
  require(workspace.undo() && workspace.canRedo());

  canvas.document.applyStroke({{0, 23}}, "Paint");
  require(canvas.mapDataModified() && !workspace.canRedo() && !workspace.redo());
  require(canvas.document.cells().front() == 23 && tree.canRedo());
  canvas.document.undo();

  canvas.layers.front().applyStroke({{1, 42}}, "Tile");
  require(!workspace.canRedo() && !workspace.redo());
  canvas.layers.front().undo();

  require(canvas.moveEvent(canvas.eventRow(1), 4, 3) && !workspace.canRedo() && !workspace.redo());
  require(canvas.undoEvent() == 1 && workspace.canRedo());
  require(canvas.regions.setName(7, "Pines") && canvas.regions.setColor(7, 0xff8844));
  require(workspace.isModified() && !canvas.mapDataModified() && workspace.capture() && workspace.canRedo());
  require(workspace.request(Action::Delete, 4) && workspace.isOpen() && !workspace.canRedo() && !workspace.redo());
  fixture.send({.type = KeyEscape});
  require(!workspace.isOpen() && workspace.canRedo() && workspace.redo());
  require(canvas.entry.id == 1 && canvas.regions.name(7) == "Pines" && canvas.regions.canUndo());
  require(workspace.save() && !workspace.isModified() && fixture.project.documents->find(canvas.path) == original);
  require(readData(canvas.path) == original->value());
  const auto saved = readData(fixture.regions / "Regions001.json");
  const auto& region = saved.at("regions").at("7");
  require(region.at("name") == "Pines" && region.at("color") == 0xff8844);
}

void saveAcrossMaps(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  auto& tree = fixture.tree;
  workspace.strokeActive = [] {
    return true;
  };
  require(!workspace.select(4) && !workspace.save() && canvas.entry.id == 1 && fixture.replacements == 0);
  workspace.strokeActive = {};
  canvas.layers.at(0).applyStroke({{0, 20}}, "West");
  require(canvas.regions.setName(7, "Pines"));
  require(!workspace.select(9) && canvas.entry.id == 1 && canvas.isModified() && fixture.replacements == 0);
  require(workspace.select(4) && fixture.selected == 1 && tree.mapModified(1));
  require(tree.map(1)->at("data").at(0) == 20 && fixture.project.maps.front().scrollX == 12);
  canvas.layers.at(0).applyStroke({{0, 40}}, "East");
  require(canvas.regions.setColor(7, 0xff8844));
  require(workspace.select(1) && canvas.regions.name(7) == "Pines" && canvas.regions.canUndo());
  canvas.layers.at(0).applyStroke({{1, 30}}, "West");
  require(workspace.capture() && workspace.isModified());
  canvas.layers.at(0).applyStroke({{2, 31}}, "West");
  require(workspace.capture() && tree.map(1)->at("data").at(2) == 31);
  const auto inactive = fixture.regions / "Regions004.json";
  const auto original = readData(inactive);
  writeData(inactive, {{"external", 43}});
  require(!workspace.save() && workspace.isModified());
  require(readData(fixture.data / files::mapName(1)) == mapData(1));
  require(readData(fixture.data / files::mapName(4)) == mapData(4));
  require(!fs::exists(fixture.regions / "Regions001.json") && readData(inactive).at("external") == 43);
  writeData(inactive, original);
  require(workspace.save() && !workspace.isModified());
  require(readData(fixture.data / files::mapName(1)).at("data").at(1) == 30);
  require(readData(fixture.data / files::mapName(4)).at("data").at(0) == 40);
  require(readData(fixture.regions / "Regions001.json").at("regions").at("7").at("name") == "Pines");
  require(readData(inactive).at("regions").at("7").at("color") == 0xff8844 && readData(inactive).at("plugin") == 43);
  require(!fixture.project.documents->find(fixture.data / files::mapName(7)));
  require(workspace.select(4) && canvas.regions.color(7) == 0xff8844);
}

void saveWithOpenDraft(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  fixture.canvas.layers.at(0).applyStroke({{0, 31}}, "West");
  require(workspace.select(4));
  require(workspace.showMapReference(4, 0));
  const auto* encounters = dynamic_cast<glacier::TableView*>(fixture.control("encounterList"));
  require(encounters != nullptr && encounters->selectedRow() == 0);
  auto* width = dynamic_cast<glacier::SpinBox*>(fixture.control("width"));
  require(width != nullptr);
  width->setValue(11);
  const auto* draft = workspace.activeDialog();
  require(draft != nullptr && !workspace.save());

  const auto west = fixture.data / files::mapName(1);
  const auto original = readData(west);
  writeData(west, mapData(99));
  require(!workspace.saveForExit() && workspace.isModified());
  require(workspace.activeDialog() == draft && width->value() == 11 && readData(west) == mapData(99));
  writeData(west, original);
  require(workspace.saveForExit() && !workspace.isModified());
  require(!workspace.open() && workspace.activeDialog() == draft && width->value() == 11);
  require(workspace.activeDialog() == draft && width->value() == 11);
  require(readData(west).at("data").at(0) == 31 && readData(fixture.data / files::mapName(4)).at("width") == 6);
  fixture.press("cancel");
  require(!workspace.isOpen() && fixture.canvas.document.width == 6);
}

void searchMaps(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& browser = fixture.browser;
  auto& form = browser.widget();
  const auto* search = dynamic_cast<glacier::LineEdit*>(form.widget("searchMaps"));
  require(search != nullptr);

  const auto press = [&](const char* id) {
    const auto* button = dynamic_cast<glacier::PushButton*>(form.widget(id));
    require(button != nullptr && button->isEnabled());
    const auto point = glacier::util::rectCenter(button->geometry());

    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      browser.handle({.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  };

  require(browser.handle({.type = KeyFind}));
  require(browser.handle({.type = TextInput, .text = "s森t"}));
  require(browser.handle({.type = KeyHome}));
  require(browser.handle({.type = KeyRight}));
  require(browser.handle({.type = KeyDelete}));
  require(search->text() == "st" && browser.tree().rowCount() == 4);
  require(browser.handle({.type = KeyUndo}) && search->text() == "s森t");
  require(browser.handle({.type = KeyRedo}) && search->text() == "st");
  require(!fixture.workspace.canUndo() && !fixture.workspace.isOpen());

  press("previousMap");
  require(fixture.canvas.entry.id == 7);
  press("nextMap");
  require(fixture.canvas.entry.id == 1);
  press("nextMap");
  require(fixture.canvas.entry.id == 4 && fixture.canvas.source() == mapData(4));
  press("clearSearch");
  require(search->isFocused() && search->text().empty() && browser.tree().rowCount() == 5);
  require(fixture.canvas.entry.id == 4 && !fixture.workspace.canUndo());
  require(!form.widget("clearSearch")->isEnabled() && !form.widget("nextMap")->isEnabled() && !form.widget("previousMap")->isEnabled());
  require(browser.handle({.type = KeyUndo}) && search->text().empty());
  require(browser.handle({.type = KeyTab}) && browser.tree().isFocused());
  require(!browser.handle({.type = KeyUndo}));
}

void clipboardAndTree(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  const auto& tree = fixture.tree;
  auto& browser = fixture.browser;
  require(canvas.regions.setName(7, "Forest"));
  browser.tree().setFocused(true);
  require(browser.handle({.type = KeyCopy}));
  const auto copied = ClipboardManager::instance().get(ClipboardManager::Kind::Map);
  if (!copied) {
    require(false);
    return;
  }

  require(copied->size() == 2 && (*copied).at(1).at("id") == 1 && (*copied).at(0) == mapData(1));
  auto invalid = *copied;
  invalid.at(0).at("tilesetId") = 99;
  require(ClipboardManager::instance().set(ClipboardManager::Kind::Map, invalid));
  require(!workspace.request(Action::Paste, 4) && tree.info(2) == nullptr && !tree.canUndo() && canvas.entry.id == 1);
  require(workspace.request(Action::Copy, 1) && workspace.request(Action::Paste, 4));
  require(canvas.entry.id == 2 && canvas.entry.parentId == 4 && canvas.regions.name(7) == "Forest");
  const auto& commands = canvas.source().at("events").at(1).at("pages").at(0).at("list");
  require(commands.at(0).at("parameters").at(1) == 2 && commands.at(0).at("plugin") == "retain" && commands.at(1).at("parameters").at(1) == 4);
  require(workspace.undo() && tree.info(2) == nullptr && canvas.entry.id == 1 && workspace.canRedo());
  require(workspace.redo() && canvas.entry.id == 2 && canvas.regions.name(7) == "Forest");
  browser.tree().setFocused(true);
  require(browser.handle({.type = KeyCut}) && tree.info(2) != nullptr);
  require(!workspace.request(Action::Paste, 2) && canvas.entry.id == 2 && tree.info(2) != nullptr);
  require(workspace.request(Action::Paste, 1) && canvas.entry.id == 2 && canvas.entry.parentId == 1 && tree.info(3) == nullptr);
  require(browser.handle({.type = KeyFind}) && !browser.tree().isFocused());
  require(browser.handle({.type = KeyDelete}) && !workspace.isOpen());
  require(browser.handle({.type = KeyTab}) && browser.tree().isFocused());
  require(browser.handle({.type = KeyDelete}) && workspace.isOpen());
  fixture.send({.type = KeyEscape});
  require(tree.info(2) != nullptr && !workspace.isOpen());
  require(workspace.request(Action::Delete, 2));
  fixture.send({.type = KeyEnter});
  require(tree.info(2) == nullptr && canvas.entry.id == 1);
  // An unsaved deletion still owns the region history for its ID.
  require(workspace.request(Action::Copy, 4) && workspace.request(Action::Paste, 1));
  require(canvas.entry.id == 3 && canvas.regions.name(7).empty());
  require(workspace.undo() && workspace.undo());
  require(canvas.entry.id == 2 && canvas.regions.name(7) == "Forest");
  require(!workspace.request(Action::Delete, 7) && tree.info(7) != nullptr);
  require(workspace.select(4) && fixture.selected == 2);
  require(workspace.request(Action::Delete, 2));
  fixture.send({.type = KeyEnter});
  require(tree.info(2) == nullptr && canvas.entry.id == 4 && fixture.selected == 1);
}

void shiftAndCreate(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  const auto& tree = fixture.tree;
  const auto enterOffsets = [&] {
    require(workspace.request(Action::Shift, 1));
    fixture.send({.type = TextInput, .text = "-2"});
    fixture.send({.type = KeyTab});
    fixture.send({.type = TextInput, .text = "-3"});
  };

  enterOffsets();
  fixture.press("cancel");
  require(!workspace.isOpen() && !workspace.isModified() && !workspace.canUndo() && canvas.source() == mapData(1));

  for (const bool keyboard : {false, true}) {
    enterOffsets();

    if (keyboard) {
      fixture.send({.type = KeyEnter});
    } else {
      fixture.press("ok");
    }

    require(!workspace.isOpen() && workspace.canUndo());
    const auto& tiles = canvas.source().at("data");
    const auto& gate = canvas.source().at("events").at(1);
    require(tiles.at(16) == 1 && tiles.at(136) == 0x10003 && tiles.at(166) == 7);
    require(gate.at("x") == 5 && gate.at("y") == 4);
    require(workspace.undo() && !workspace.isModified() && canvas.source() == mapData(1));
  }

  require(workspace.request(Action::Shift, 1));
  fixture.send({.type = KeyUp});
  fixture.send({.type = KeyEnter});
  require(!workspace.isOpen() && workspace.canUndo() && canvas.source().at("data").at(1) == 1);
  require(canvas.source().at("data").at(121) == 0x10003 && canvas.source().at("events").at(1).at("x") == 2);
  require(workspace.undo() && !workspace.isModified() && canvas.source() == mapData(1));
  require(workspace.redo() && canvas.source().at("events").at(1).at("x") == 2);
  require(workspace.request(Action::New, 1));
  fixture.press("ok");
  require(!workspace.isOpen() && canvas.entry.id == 2 && canvas.entry.parentId == 1 && canvas.document.width == 17);
  require(!workspace.reload() && !workspace.isOpen());
  require(workspace.request(Action::Properties, 2));
  auto* width = dynamic_cast<glacier::SpinBox*>(fixture.control("width"));
  require(width != nullptr);
  width->setValue(20);
  fixture.press("apply");
  require(workspace.isOpen() && canvas.document.width == 20);
  fixture.press("cancel");
  require(workspace.undo() && canvas.document.width == 17 && canvas.entry.id == 2);
  require(workspace.undo() && canvas.entry.id == 1 && tree.info(2) == nullptr);
  require(workspace.request(Action::New, 0));
  // A file appearing while a dialog is open may not silently retarget links.
  writeData(fixture.data / files::mapName(2), mapData(2));
  fixture.press("ok");
  require(workspace.isOpen() && tree.info(2) == nullptr && tree.info(3) == nullptr && canvas.entry.id == 1);
  fixture.press("cancel");
  require(workspace.request(Action::SavePreset, 1));
  fixture.press("cancel");
  require(!workspace.isOpen());
  std::error_code error;
  const auto samples = fixture.root / "samplemaps";
  require(fs::create_directory(samples, error));
  auto sample = MapOperations::create(8, 7);
  sample.at("displayName") = "Garden";
  writeData(samples / files::mapName(3), sample);
  require(workspace.request(Action::Sample, 0));
  auto* dialog = dynamic_cast<editor::MapSampleDialog*>(workspace.activeDialog());
  require(dialog != nullptr);
  dialog->open(fixture.root);
  fixture.send({.type = KeyEnter});
  require(!workspace.isOpen() && canvas.entry.id == 3 && canvas.entry.name == "Garden" && canvas.source() == sample);
}

void reloadAndHistory(render::Renderer& renderer) {
  Fixture fixture(renderer);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  auto& tree = fixture.tree;
  canvas.layers.at(0).applyStroke({{0, 27}}, "West");
  require(workspace.select(4));
  canvas.layers.at(0).applyStroke({{1, 28}}, "East");
  require(canvas.regions.setName(7, "Temporary"));
  require(workspace.reload() && workspace.isOpen());
  fixture.send({.type = KeyEscape});
  require(canvas.layers.at(0).cells().at(1) == 28 && canvas.regions.name(7) == "Temporary");
  require(workspace.capture());
  writeData(fixture.data / files::mapName(4), Json::object());
  require(workspace.reload());
  fixture.send({.type = KeyEnter});
  require(!workspace.error().empty() && canvas.layers.at(0).cells().at(1) == 28 && tree.mapModified(4));
  auto external = mapData(4);
  external.update({{"note", "Other editor"}});
  writeData(fixture.data / files::mapName(4), external);
  require(workspace.reload());
  fixture.send({.type = KeyEnter});
  require(canvas.source() == external && canvas.regions.name(7).empty() && !tree.mapModified(4));
  require(tree.mapModified(1) && workspace.isModified());
  require(workspace.save() && readData(fixture.data / files::mapName(1)).at("data").at(0) == 27);
  require(readData(fixture.data / files::mapName(4)) == external);
  require(tree.move(4, 9, editor::MapTreeDocument::Drop::Into));
  fixture.browser.changed.emit();
  require(canvas.entry.parentId == 9);
  require(workspace.request(Action::Delete, 4));
  fixture.send({.type = KeyEnter});
  require(!workspace.error().empty() && canvas.entry.id == 4 && tree.info(4) != nullptr && tree.info(4)->at("parentId") == 9);
  require(workspace.undo() && canvas.entry.parentId == 0 && canvas.source() == external);
  require(workspace.request(Action::Shift, 4));
  fixture.project.documents = std::make_shared<rpgm::DatabaseDocuments>(fixture.data);
  fixture.send({.type = KeyEnter});
  require(!workspace.isOpen() && tree.info(4) == nullptr && canvas.source() == external && !workspace.save());
}

void mergeDefinitions(render::Renderer& renderer, Marker marker) {
  Fixture fixture(renderer, false, true, marker);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  require(canvas.regions.setName(1, "Reserved"));
  require(canvas.regions.setName(7, "Forest"));
  require(canvas.regions.setColor(8, 0x123456));
  require(canvas.regions.setName(9, "Common"));
  require(workspace.select(4));
  require(canvas.regions.setName(7, "River"));
  require(canvas.regions.setColor(8, 0x654321));
  require(canvas.regions.setName(9, "Common"));
  require(canvas.regions.setColor(9, 0xabcdef));
  require(workspace.select(1) && workspace.merge(1));
  fixture.press("add");
  fixture.send({.type = TextInput, .text = "East"});
  fixture.send({.type = KeyEnter});
  fixture.press("ok");
  require(workspace.isOpen() && fixture.tree.info(2) == nullptr);
  fixture.press("ok");
  require(!workspace.isOpen() && canvas.entry.id == 2);
  const int river = canvas.document.cells().at(6);
  require(river == 2 && canvas.document.cells().front() == 7);
  require(canvas.regions.name(1) == "Reserved" && canvas.regions.name(7) == "Forest" && canvas.regions.name(river) == "River");
  require(canvas.regions.color(8) == 0x123456 && canvas.regions.color(3) == 0x654321);
  require(canvas.regions.name(9) == "Common" && canvas.regions.color(9) == 0xabcdef && !canvas.regions.color(4));
  require(workspace.undo() && canvas.entry.id == 1 && workspace.redo() && canvas.regions.name(river) == "River");
  require(workspace.save());
  const auto saved = readData(fixture.data / files::mapName(2));
  const auto& rules = saved.at("encounterList");
  require(rules.size() == 1 && rules.front().at("regionSet") == Json::array({7, river}));
  const auto definitions = readData(fixture.regions / "Regions002.json").at("regions");
  require(definitions.at("2").at("name") == "River" && definitions.at("3").at("color") == 0x654321);
  require(readData(fixture.regions / "Regions004.json").at("regions").at("7").at("name") == "River");

  editor::Project reopened;
  require(!reopened.open(fixture.root).hasErrors());
  require(reopened.version.has_value() == (marker != Marker::None) && reopened.isMZ() == fixture.project.isMZ());
  editor::MapState merged;
  const int index = reopened.indexOfMap(2);
  require(index >= 0 && !merged.load(reopened, reopened.maps.at(index)).hasErrors());
  require(!merged.isModified() && merged.regions.writable() && merged.updated() == saved);
  require(merged.regions.name(7) == "Forest" && merged.regions.name(merged.document.cells().at(6)) == "River");
  require(merged.regions.color(8) == 0x123456 && merged.regions.color(3) == 0x654321 && merged.regions.color(9) == 0xabcdef);
}

void splitChildren(render::Renderer& renderer, Marker marker) {
  Fixture fixture(renderer, false, false, marker);
  auto& workspace = fixture.workspace;
  const auto& tree = fixture.tree;
  auto& canvas = fixture.canvas;
  const auto before = canvas.source();
  require(canvas.regions.setName(7, "Forest"));
  require(workspace.request(Action::Split, 1));
  fixture.press("cancel");
  require(!workspace.isOpen() && tree.info(2) == nullptr);
  require(workspace.request(Action::Split, 1));
  fixture.press("ok");
  if (workspace.isOpen()) {
    fixture.press("ok");
  }

  require(!workspace.isOpen() && fixture.failures == 0 && canvas.entry.id == 1 && canvas.source() == before);
  require(tree.info(2) != nullptr && tree.info(3) != nullptr && tree.info(2)->at("parentId") == 1 && tree.info(3)->at("parentId") == 1);
  require(tree.info(2)->at("name") != tree.info(3)->at("name"));
  require(workspace.undo() && tree.info(2) == nullptr && tree.info(3) == nullptr);
  require(workspace.redo() && tree.info(2) != nullptr && tree.info(3) != nullptr);
  require(workspace.select(2) && canvas.regions.name(7) == "Forest");
  require(workspace.save());
  require(readData(fixture.data / files::mapName(1)) == before);
  editor::Project reopened;
  require(!reopened.open(fixture.root).hasErrors());
  require(reopened.version.has_value() == (marker != Marker::None) && reopened.isMZ() == fixture.project.isMZ());
  editor::MapState child;
  for (const int id : {2, 3}) {
    const int index = reopened.indexOfMap(id);
    require(index >= 0 && !child.load(reopened, reopened.maps.at(index)).hasErrors());
    require(child.entry.id == id && !child.isModified() && child.regions.writable() && child.regions.name(7) == "Forest");
    require(MapOperations::valid(readData(fixture.data / files::mapName(id))));
    require(readData(fixture.regions / std::format("Regions{:03}.json", id)).at("regions").at("7").at("name") == "Forest");
  }
}

void mergeReservedEvent(render::Renderer& renderer, Marker marker) {
  Fixture fixture(renderer, true, false, marker);
  auto& workspace = fixture.workspace;
  const auto west = readData(fixture.data / files::mapName(1));
  const auto east = readData(fixture.data / files::mapName(4));
  require(workspace.merge(1));
  fixture.press("add");
  fixture.send({.type = TextInput, .text = "East"});
  fixture.send({.type = KeyEnter});

  constexpr int reserved = 42;
  const auto point = glacier::util::rectCenter(fixture.control("slot")->geometry());
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    fixture.send({.type = type, .x = point.x, .y = point.y, .button = 1});
  }

  fixture.send({.type = KeySelectAll, .control = true});
  fixture.send({.type = TextInput, .text = std::to_string(reserved)});
  fixture.press("assign");
  fixture.press("ok");
  require(workspace.isOpen() && fixture.tree.info(2) == nullptr);
  fixture.press("ok");
  require(!workspace.isOpen() && fixture.canvas.entry.id == 2);
  const auto preview = fixture.canvas.source();
  require(workspace.undo() && fixture.tree.info(2) == nullptr);
  require(workspace.redo() && fixture.canvas.source() == preview);
  require(workspace.save() && !workspace.isModified());

  editor::Project reopened;
  require(!reopened.open(fixture.root).hasErrors() && reopened.editMapId == 2);
  require(reopened.documents != fixture.project.documents && reopened.isMZ() == fixture.project.isMZ());
  editor::MapState merged;
  const auto index = reopened.indexOfMap(2);
  require(index >= 0 && !merged.load(reopened, reopened.maps.at(index)).hasErrors());
  require(!merged.isModified() && merged.updated() == preview);
  const auto& events = merged.source().at("events");
  require(events.size() == reserved + 1 && events.at(1).at("id") == 1 && events.at(3).is_null());
  const auto& gate = events.at(reserved);
  require(gate.at("id") == reserved && gate.at("x") == 7 && gate.at("y") == 2);

  // East's exchange referenced a missing event. West's gate now owns ID 1.
  const auto& exchange = gate.at("pages").front().at("list").front().at("parameters");
  require(exchange.at(0) == reserved && exchange.at(2) == reserved + 1);
  const auto& transfer = events.at(1).at("pages").front().at("list").back();
  require(transfer.at("parameters").at(1) == 2 && transfer.at("parameters").at(2) == 8 && transfer.at("plugin") == "retain");
  require(readData(fixture.data / files::mapName(1)) == west && readData(fixture.data / files::mapName(4)) == east);
}

void mergeAndGenerate(render::Renderer& renderer) {
  Fixture fixture(renderer, true);
  auto& workspace = fixture.workspace;
  auto& canvas = fixture.canvas;
  require(canvas.regions.setName(7, "Forest"));
  require(workspace.select(4) && canvas.regions.setName(7, "River"));
  require(workspace.select(1) && workspace.merge(1));
  fixture.press("add");
  fixture.send({.type = TextInput, .text = "East"});
  fixture.send({.type = KeyEnter});
  const auto* merge = dynamic_cast<editor::MergeMapsDialog*>(workspace.activeDialog());
  require(merge != nullptr && merge->placements().size() == 2);
  fixture.press("ok");
  require(workspace.isOpen() && fixture.tree.info(2) == nullptr);
  fixture.press("ok");
  require(!workspace.isOpen() && canvas.entry.id == 2 && canvas.document.width == 12);
  const int east = canvas.document.cells().at(6);
  require(east > 0 && east != 7 && canvas.regions.name(7) == "Forest" && canvas.regions.name(east) == "River");
  const auto& commands = canvas.source().at("events").at(1).at("pages").at(0).at("list");
  require(commands.at(0).at("parameters").at(1) == 2 && commands.at(1).at("parameters").at(1) == 2 && commands.at(1).at("parameters").at(2) == 8);
  require(workspace.undo() && canvas.entry.id == 1 && workspace.redo() && canvas.regions.name(east) == "River");
  const auto before = canvas.source();
  fixture.browser.canGenerateDungeon = [] {
    return false;
  };
  require(!workspace.request(Action::Dungeon, 2) && !workspace.isOpen());
  fixture.browser.canGenerateDungeon = [] {
    return true;
  };
  const auto image = [](unsigned width, unsigned height) {
    const std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4, 255);
    return glacier::Image::fromRGBA8(width, height, pixels);
  };

  canvas.tiles.images.at(3) = image(16 * 16, 15 * 16);
  canvas.tiles.images.at(4) = image(8 * 16, 16 * 16);
  require(workspace.request(Action::Dungeon, 2));
  fixture.send({.type = KeyEnter});
  require(!workspace.isOpen() && workspace.error().empty() && canvas.source().at("data") != before.at("data"));
  require(canvas.source().at("events") == before.at("events") && canvas.regions.name(east) == "River");
  require(workspace.undo() && canvas.source() == before && canvas.regions.name(east) == "River");
  require(workspace.save());
  const auto saved = readData(fixture.data / files::mapName(2));
  const auto& events = saved.at("events");
  require(events.size() == 3);
  const auto& exchange = events.at(2).at("pages").front().at("list").front().at("parameters");
  // East has no event 1. Its exchange must not start moving West's gate.
  require(exchange == Json::array({2, 2, 3, 0, 0}));
  const auto original = readData(fixture.data / files::mapName(4));
  require(original.at("events").at(3).at("pages").front().at("list").front().at("parameters") == Json::array({3, 2, 1, 0, 0}));
}
} // namespace

int main() {
  const glacier::Application application("Map workspace tests");
  render::Renderer renderer({.vsync = false, .initialWidth = 1200, .initialHeight = 800});
  tilesetReferences(renderer);
  importEvents(renderer);
  startReferences(renderer);
  playerMarker(renderer);
  writeMapPlanes();
  mismatchedLayers(renderer);
  directEventPositions(renderer);
  regionHistory(renderer);
  saveAcrossMaps(renderer);
  saveWithOpenDraft(renderer);
  searchMaps(renderer);
  clipboardAndTree(renderer);
  shiftAndCreate(renderer);
  reloadAndHistory(renderer);
  mergeAndGenerate(renderer);
  for (const auto marker : {Marker::None, Marker::MV, Marker::MZ}) {
    splitChildren(renderer, marker);
    mergeDefinitions(renderer, marker);
    mergeReservedEvent(renderer, marker);
  }
}
