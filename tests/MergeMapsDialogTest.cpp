#include "Editor/Map/MergeMapsDialog.hpp"
#include "Editor/Map/MapAssembly.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/MapData.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#if __has_include("glacier/core/LayoutDirection.hpp")
#include "glacier/core/LayoutDirection.hpp"
#endif

#include "Database/MapPlacement.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
namespace render = glacier::render;
namespace util = glacier::util;
using editor::MapOperations;
using editor::MapTreeDocument;
using editor::MergeMapsDialog;
using editor::Project;
using glacier::JsonLayout;
using glacier::Label;
using rpgm::MapPlacement;

using glacier::Rect;
using Json = MapOperations::Json;

void require(bool condition, const std::source_location where = std::source_location::current()) {
  if (!condition) {
    std::println(stderr, "Merge maps dialog failed at line {}", where.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using enum render::InputEventType;
  Project project;
  namespace fs = std::filesystem;
  const fs::path root = "merge-dialog-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  project.data = root / "data";
  project.tileSize = 48;
  project.editMapId = 1;
  constexpr int largeId = 10003;
  project.maps = {{.id = 1, .name = "West"}, {.id = 4, .name = "East"}, {.id = 5, .name = "Lake"}, {.id = 7, .name = "Tower"}, {.id = 9, .name = "Invalid"}, {.id = largeId, .name = "Bridge"}};
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
  const auto publish = [&](std::string_view file, const Json& data) {
    project.documents->publish(rpgm::files::dataFile(project.data, file), std::make_shared<rpgm::JsonTransaction>(data, data.dump()));
  };

  Json index = Json::array();
  index.get_ref<Json::array_t&>().resize(largeId + 1);

  for (const auto& map : project.maps) {
    index.at(map.id) = MapOperations::info(map.id, 0, map.id, map.name);
  }

  publish(rpgm::files::MAP_INFOS, index);
  publish(rpgm::files::SYSTEM, {{"editMapId", 1}});
  const Json tileset{{"name", "Outside"}, {"tilesetNames", std::vector<std::string>(9)}};
  publish(rpgm::files::TILESETS, Json::array({nullptr, tileset, tileset}));
  publish(rpgm::files::mapName(1), MapOperations::create(6, 4));
  publish(rpgm::files::mapName(4), MapOperations::create(2, 4));
  publish(rpgm::files::mapName(5), MapOperations::create(4, 4, 2));
  publish(rpgm::files::mapName(7), MapOperations::create(rpgm::mapData::STANDARD_SIDE, 3));
  publish(rpgm::files::mapName(9), Json::object());
  publish(rpgm::files::mapName(largeId), MapOperations::create(6, 4));

  MapTreeDocument document;
  require(document.open(project));
  // Unsaved dimensions must win over the original transaction.
  require(document.edit(4, Json::object(), MapOperations::create(6, 4)));

  constexpr Rect area{.x = 0, .y = 0, .width = 920, .height = 680};
  MergeMapsDialog dialog;
#if __has_include("glacier/core/LayoutDirection.hpp")
  dialog.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
#endif
  int accepted = 0;
  int calls = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });
  require(!dialog.open(project, document, 3));
  require(!dialog.open(project, document, 9));
  require(dialog.open(project, document, 1));
  dialog.layout(area);
  const auto* form = dynamic_cast<const JsonLayout*>(dialog.children().back().get());
  require(form != nullptr && dialog.name() == "Merged Map");
  const auto control = [&](const char* id) {
    auto* widget = form->widget(id);
    require(widget != nullptr);
    return widget;
  };

  const auto text = [&](const char* id) {
    const auto* label = dynamic_cast<const Label*>(control(id));
    require(label != nullptr);
    return label->text();
  };

  const auto send = [&](const render::InputEvent& event) {
    dialog.handle(event, area);
    dialog.layout(area);
  };

  const auto click = [&](const char* id) {
    const auto point = util::rectCenter(control(id)->geometry());

    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      send({.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  };

  const auto add = [&](std::string query) {
    click("add");
    send({.type = TextInput, .text = std::move(query)});
    send({.type = KeyEnter});
  };

  const auto ready = [&] {
    return control("ok")->isEnabled();
  };
  require(!ready() && dialog.placements() == std::vector<MapPlacement>{{.mapId = 1, .x = 0, .y = 0}});
  add("West");
  send({.type = KeyEscape});
  require(dialog.isOpen() && dialog.placements().size() == 1);
  auto malformed = MapOperations::create(6, 4);
  malformed.at("events") = Json::array({nullptr, {{"id", 2}, {"x", 0}, {"y", 0}, {"pages", Json::array()}}});
  publish(rpgm::files::mapName(9), malformed);
  require(document.map(9) != nullptr);
  add("Invalid");
  require(dialog.isOpen() && !ready() && dialog.placements().size() == 1 && text("status").contains("map 9"));

  malformed.at("events").at(1).erase("id");
  publish(rpgm::files::mapName(9), malformed);
  add("Invalid");
  require(dialog.isOpen() && !ready() && dialog.placements() == std::vector<MapPlacement>{{.mapId = 1}} && text("status").contains("map 9"));

  add("Lake");
  require(!ready() && dialog.placements().size() == 1 && text("status").contains("tileset"));
  click("ok");
  require(dialog.isOpen() && accepted == 0);
  add("East");
  require(ready() && dialog.placements() == std::vector<MapPlacement>{{.mapId = 1, .x = 0, .y = 0}, {.mapId = 4, .x = 6, .y = 0}});
  require(text("dimensions") == "12 × 4 tiles" && text("settings").contains("West"));

  // A third map can overlap both neighbours. Removing it must leave the
  // original collision active until those maps touch only along their edges.
  const auto setColumn = [&](std::string value) {
    click("x");
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = std::move(value)});
  };

  setColumn("3");
  require(!ready() && text("dimensions") == "9 × 4 tiles");
  add("Bridge");
  require(dialog.placements().size() == 3 && !ready());
  setColumn("2");
  require(!ready() && text("dimensions") == "9 × 4 tiles");
  click("remove");
  require(dialog.placements().size() == 2 && !ready() && text("status").contains("overlap"));
  setColumn("6");
  require(ready() && text("dimensions") == "12 × 4 tiles");

  auto center = util::rectCenter(control("preview")->geometry());
  const auto drag = [&](float dx, float dy) {
    // Grab the centre of the right-hand map and move in logical pixels.
    send({.type = MouseDown, .x = center.x + 72, .y = center.y, .button = 1});
    require(control("preview")->isPressed());
    send({.type = MouseMove, .x = center.x + 72 + dx, .y = center.y + dy, .leftButtonHeld = true});
  };

  const auto zoom = [&](float steps) {
    send({.type = MouseMove, .x = center.x, .y = center.y});
    send({.type = MouseWheel, .y = steps});
  };

  drag(-48, 0);
  require(!ready());
  send({.type = MouseMove, .x = center.x, .y = center.y, .leftButtonHeld = false});
  require(!control("preview")->isPressed() && ready() && dialog.placements().back().x == 6);

  zoom(3);
  drag(-15, 0);
  require(ready() && dialog.placements().back().x == 6);
  send({.type = KeyEscape});
  drag(-30, 0);
  require(!ready() && dialog.placements().back().x == 5);
  send({.type = KeyEscape});
  zoom(-4);
  drag(-15, 0);
  require(!ready() && dialog.placements().back() == MapPlacement{.mapId = 4, .x = 5, .y = 0});
  send({.type = KeyEscape});
  require(dialog.isOpen() && ready() && dialog.placements().back().x == 6);
#if __has_include("glacier/core/LayoutDirection.hpp")
  drag(-12, 0);
  require(dialog.placements().back().x == 5);
  dialog.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  dialog.handle({.type = MouseMove, .x = center.x, .y = center.y, .leftButtonHeld = true}, area);
  require(!control("preview")->isPressed() && ready() && dialog.placements().back().x == 6);
  require(control("preview")->geometry().right() < control("maps")->geometry().x);
  require(control("x")->geometry().x > control("y")->geometry().x);
  center = util::rectCenter(control("preview")->geometry());
#endif

  drag(17, -14);
  send({.type = FocusLost});
  require(!control("preview")->isPressed() && dialog.placements().back() == MapPlacement{.mapId = 4, .x = 6, .y = 0});
  drag(-288, -24);
  send({.type = MouseUp, .x = center.x - 216, .y = center.y - 24, .button = 1});
  require(ready() && text("dimensions") == "12 × 5 tiles" && dialog.placements().back() == MapPlacement{.mapId = 4, .x = -6, .y = -1});
  send({.type = KeyRight});
  require(!ready() && text("status").contains("overlap"));
  send({.type = KeyLeft});
  require(ready());

  click("x");
  send({.type = TextInput, .text = "17"});
  send({.type = KeyLeft});
  send({.type = KeyDelete});
  require(dialog.placements().back().x == 1 && !ready());
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "-12"});
  send({.type = KeyLeft});
  send({.type = TextInput, .text = "0"});
  require(dialog.placements().back().x == -102 && ready());
  send({.type = KeyEscape});
  require(dialog.isOpen() && dialog.placements().back().x == -6 && ready());

  click("x");
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "-"});
  send({.type = TextInput, .text = "251"});
  require(ready() && text("dimensions") == "257 × 5 tiles");
  send({.type = KeyUp});
  require(ready() && text("dimensions") == "256 × 5 tiles");
  click("y");
  send({.type = TextInput, .text = "253"});
  require(!ready() && text("dimensions") == "256 × 257 tiles" && text("status").contains(std::to_string(rpgm::mapData::MAX_CELLS)));
  click("y");
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "0"});
  require(dialog.placements().back().y == 0 && ready());
  click("name");
  send({.type = KeyHome});
  send({.type = KeyDelete, .shift = true});
  require(dialog.name() == "erged Map" && ready());
  send({.type = KeyRight, .shift = true});
  send({.type = KeyRight, .shift = true});
  send({.type = KeyDelete});
  require(dialog.name() == "ged Map" && dialog.placements().size() == 2);
  send({.type = KeyEnd});
  send({.type = KeyDelete});
  require(dialog.name() == "ged Map");
  send({.type = KeySelectAll});
  send({.type = KeyDelete});
  require(dialog.name().empty() && !ready());
  send({.type = TextInput, .text = "Camp"});
  require(ready() && dialog.name() == "Camp");
  dialog.setValidator([&](const std::vector<MapPlacement>& placements, const std::string& name, std::string& message) {
    require(placements == dialog.placements() && name == "Camp");
    message = ++calls == 1 ? "Blocked" : "Check references";
    if (calls >= 3) {
      message += "\n1\n2\n3\n4\n5\n6\n7\n8";
      message += calls == 3 ? "a" : "b";
    }

    return calls != 1;
  });

  click("ok");
  require(dialog.isOpen() && calls == 1 && text("status") == "Blocked");
  click("ok");
  require(dialog.isOpen() && calls == 2 && text("settings") == "Check references");
  click("x");
  send({.type = KeyUp});
  click("ok");
  require(dialog.isOpen() && accepted == 0 && calls == 3);
  const auto* warnings = dynamic_cast<const glacier::MultiLineLabel*>(control("warnings"));
  require(warnings != nullptr && warnings->isVisible());
  const auto cursor = util::rectCenter(warnings->geometry());
  send({.type = MouseMove, .x = cursor.x, .y = cursor.y});
  send({.type = MouseWheel, .y = -3});
  require(warnings->firstVisibleLine() > 0);
  click("ok");
  require(dialog.isOpen() && accepted == 0 && calls == 4);
  click("ok");
  require(!dialog.isOpen() && accepted == 1 && calls == 5 && dialog.name() == "Camp" && dialog.placements().back() == MapPlacement{.mapId = 4, .x = -249, .y = 0});

  dialog.setValidator({});
  require(dialog.open(project, document, 0));
  dialog.layout(area);
  require(!ready() && dialog.placements().empty() && !control("remove")->isEnabled());
  add("West");
  add("Tower");
  require(ready() && dialog.placements().back() == MapPlacement{.mapId = 7, .x = 0, .y = 4});
  send({.type = KeyHome});
  send({.type = KeyDelete});
  require(!ready() && dialog.placements().front().mapId == 7 && text("settings").contains("Tower"));
  click("remove");
  require(dialog.placements().empty());
  add("Lake");
  require(dialog.placements() == std::vector<MapPlacement>{{.mapId = 5, .x = 0, .y = 0}});
  click("cancel");
  require(!dialog.isOpen() && accepted == 1);
  require(dialog.open(project, document, largeId));
  dialog.layout(area);
  require(text("settings").contains("10003  Bridge"));
  click("cancel");
  require(!dialog.isOpen() && accepted == 1);
  for (const auto* neighbor : {"East", "Tower"}) {
    require(dialog.open(project, document, 1));
    dialog.layout(area);
    for (const auto* axis : {"x", "y"}) {
      click(axis);
      send({.type = KeySelectAll, .control = true});
      send({.type = TextInput, .text = "999"});
    }

    add(neighbor);
    const auto positions = dialog.placements();
    require(ready() && positions.size() == 2 && positions.front() == MapPlacement{.mapId = 1, .x = 999, .y = 999});
    if (positions.back().mapId == 4) {
      require(positions.back() == MapPlacement{.mapId = 4, .x = 993, .y = 999} && text("dimensions") == "12 × 4 tiles");
    } else {
      require(positions.back() == MapPlacement{.mapId = 7, .x = 999, .y = 996} && text("dimensions") == "256 × 7 tiles");
    }

    click("cancel");
  }

  const auto withEvent = [](std::string name) {
    auto map = MapOperations::create(6, 4);
    auto& events = map.at("events").get_ref<Json::array_t&>();
    events.resize(4);
    events.at(3) = {{"id", 3}, {"name", std::move(name)}, {"x", 2}, {"y", 1}, {"pages", Json::array()}};
    return map;
  };
  require(document.edit(1, Json::object(), withEvent("Guard")));
  require(document.edit(4, Json::object(), withEvent("Archer")));
  require(dialog.open(project, document, 1));
  dialog.layout(area);
  add("East");
  const auto verifySlots = [&](int guard, int archer, int selected) {
    const auto* slot = dynamic_cast<const glacier::SpinBox*>(control("slot"));
    require(slot != nullptr && slot->value() == selected);
    const auto* event = dynamic_cast<const glacier::PushButton*>(control("event"));
    require(event && event->text().ends_with(selected == guard ? "Guard" : "Archer"));
    Json result;
    std::string error;
    std::vector<std::string> warnings;
    require(editor::MapAssembly::compose(document, dialog.placements(), 2, result, error, warnings));
    const auto& events = result.at("events");
    require(events.at(guard).at("name") == "Guard" && events.at(guard).at("id") == guard);
    require(events.at(archer).at("name") == "Archer" && events.at(archer).at("id") == archer);
  };

  const auto assign = [&](std::string value = "42") {
    click("slot");
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = std::move(value)});
    click("assign");
  };
  verifySlots(1, 2, 2);
  assign("1");
  verifySlots(2, 1, 1);
  click("auto");
  verifySlots(1, 2, 2);
  assign();
  verifySlots(1, 42, 42);
  click("remove");
  require(dialog.placements().size() == 1);
  add("East");
  verifySlots(1, 2, 2);
  assign();
  require(dialog.placements().back().eventSlots.at(3) == 42 && control("auto")->isEnabled());
  click("event");
  send({.type = TextInput, .text = "Guard"});
  send({.type = KeyEnter});
  assign();
  require(dialog.placements().front().eventSlots.empty() && text("status").contains("Archer"));
  verifySlots(1, 42, 1);
  click("event");
  send({.type = TextInput, .text = "Archer"});
  send({.type = KeyEnter});
  click("auto");
  require(dialog.placements().back().eventSlots.empty() && !control("auto")->isEnabled());
  assign();
  center = util::rectCenter(control("preview")->geometry());
  zoom(3);
  drag(48, 0);
  send({.type = MouseUp, .x = center.x + 120, .y = center.y, .button = 1});
  require(dialog.placements().back().x == 7 && dialog.placements().back().eventSlots.at(3) == 42 && ready());
  const auto frame = control("preview")->geometry();
  const auto beforePan = dialog.placements();
  const auto pan = [&](float startX, float startY, float endX, float endY) {
    send({.type = MouseDown, .x = startX, .y = startY, .button = 1});
    require(!control("preview")->isPressed());
    send({.type = MouseMove, .x = endX, .y = endY, .leftButtonHeld = true});
    send({.type = MouseUp, .x = endX, .y = endY, .button = 1});
    require(dialog.placements() == beforePan);
  };
  pan(center.x, frame.bottom() - 6, center.x + 56, frame.bottom() - 6);
  pan(frame.right() - 6, center.y, frame.right() - 6, center.y + 42);
  click("ok");
  require(!dialog.isOpen() && dialog.placements().back().eventSlots.at(3) == 42);
  const auto config = root / "oreconfig";
  const auto file = config / "config.json";
  std::error_code error;
  require(fs::create_directory(root, error) && fs::create_directory(config, error));
  const auto openWithLimit = [&](int limit) {
    std::ofstream output(file);
    output << Json{{"objectLimits", {{"events", limit}}}};
    output.close();
    require(output.good() && dialog.open(project, document, 1));
    dialog.layout(area);
    add("East");
    const auto* slot = dynamic_cast<const glacier::SpinBox*>(control("slot"));
    require(slot != nullptr && slot->maximum() == limit);
  };

  const auto rejectMerge = [&](const std::vector<MapPlacement>& placements) {
    Json result;
    std::string reason;
    std::vector<std::string> warnings;
    require(!editor::MapAssembly::compose(document, placements, 2, result, reason, warnings));
    require(!reason.empty() && result.is_null());
  };

  openWithLimit(1);
  rejectMerge(dialog.placements());
  const auto* picker = dynamic_cast<const glacier::PushButton*>(control("event"));
  require(picker != nullptr && picker->text() == "Event limit exceeded");
  require(!ready() && !control("assign")->isEnabled() && text("status").contains("Too many events"));
  click("remove");
  require(control("assign")->isEnabled());
  click("cancel");
  openWithLimit(2);
  require(ready() && control("assign")->isEnabled());
  assign();
  require(ready() && dialog.placements().back().eventSlots.at(3) == 2);
  verifySlots(1, 2, 2);
  auto invalid = dialog.placements();
  invalid.back().eventSlots.at(3) = 3;
  rejectMerge(invalid);
  click("cancel");
  require(fs::remove(file, error) && fs::remove(config, error) && fs::remove(root, error));

  require(document.undo() && document.undo());
  require(document.isModified() && document.undo() && !document.isModified());
  return 0;
}
