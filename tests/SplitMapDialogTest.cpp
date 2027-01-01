#include "Editor/Map/SplitMapDialog.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapSplit.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"

#include <cstdlib>
#include <memory>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace render = glacier::render;
namespace util = glacier::util;
using editor::MapOperations;
using Json = MapOperations::Json;
using Pieces = std::vector<editor::MapSplit::Rect>;
using glacier::Vec2;

void require(bool condition, const std::source_location where = std::source_location::current()) {
  if (!condition) {
    std::println(stderr, "Split map dialog failed at line {}", where.line());
    std::quick_exit(EXIT_FAILURE);
  }
}

void populate(editor::Project& project) {
  project.data = "split-dialog/data";
  project.tileSize = 48;
  project.editMapId = 1;
  project.maps = {{.id = 1, .name = "Field"}};
  project.documents = std::make_shared<rpgm::DatabaseDocuments>(project.data);
  const auto publish = [&](std::string_view file, const Json& data) {
    project.documents->publish(rpgm::files::dataFile(project.data, file), std::make_shared<rpgm::JsonTransaction>(data, data.dump()));
  };

  publish(rpgm::files::MAP_INFOS, Json::array({nullptr, MapOperations::info(1, 0, 1, "Field")}));
  publish(rpgm::files::SYSTEM, {{"editMapId", 1}});
  const Json tileset{{"name", "Outside"}, {"tilesetNames", std::vector<std::string>(9)}};
  publish(rpgm::files::TILESETS, Json::array({nullptr, tileset}));
  publish(rpgm::files::mapName(1), MapOperations::create(16, 12));
}
} // namespace

int main() {
  using enum render::InputEventType;
  editor::Project project;
  populate(project);
  editor::MapTreeDocument document;
  require(document.open(project));
  editor::SplitMapDialog dialog;
  constexpr glacier::Rect area{.x = 0, .y = 0, .width = 920, .height = 720};
  int accepted = 0;
  dialog.accepted.connect([&] {
    ++accepted;
  });

  Pieces submitted;
  bool allow = false;
  std::string report = "Check links";
  dialog.setValidator([&](const Pieces& pieces, std::string& message) {
    submitted = pieces;
    message = allow ? report : "Blocked";
    return allow;
  });

  require(dialog.open(document, 1));
  dialog.layout(area);
  const auto* form = dynamic_cast<const glacier::JsonLayout*>(dialog.children().back().get());
  require(form != nullptr);
  const auto control = [&](const char* id) {
    auto* widget = form->widget(id);
    require(widget != nullptr);
    return widget;
  };

  const auto send = [&](const render::InputEvent& event) {
    dialog.handle(event, area);
    dialog.layout(area);
  };

  const auto press = [&](Vec2 start, Vec2 end, int button) {
    send({.type = MouseMove, .x = start.x, .y = start.y});
    send({.type = MouseDown, .x = start.x, .y = start.y, .button = button});
    if (start.x != end.x || start.y != end.y) {
      send({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true});
    }

    send({.type = MouseUp, .x = end.x, .y = end.y, .button = button});
  };

  const auto click = [&](const char* id) {
    const auto point = util::rectCenter(control(id)->geometry());
    press(point, point, 1);
  };

  const auto check = [&](const Pieces& expected, const std::source_location where = std::source_location::current()) {
    submitted.clear();
    click("ok");
    require(dialog.isOpen() && submitted == expected && accepted == 0, where);
  };

  const auto center = util::rectCenter(control("preview")->geometry());
  constexpr float tile = 24;
  const auto point = [&](float column, float row) {
    return Vec2{.x = center.x + ((column - 8) * tile), .y = center.y + ((row - 6) * tile)};
  };

  const Pieces halves{{.x = 0, .y = 0, .width = 8, .height = 12}, {.x = 8, .y = 0, .width = 8, .height = 12}};
  check(halves);

  // The pointer can miss the grab radius and still snap to the existing cut.
  constexpr float snapOffset = 9;
  const auto end = point(6, 6);
  for (const auto start : {Vec2{.x = center.x + snapOffset, .y = center.y}, point(4, 6)}) {
    for (const auto cancel : {KeyEscape, FocusLost, MouseMove}) {
      send({.type = MouseMove, .x = start.x, .y = start.y});
      send({.type = MouseDown, .x = start.x, .y = start.y, .button = 1});
      send({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true});
      send({.type = cancel, .x = end.x, .y = end.y, .leftButtonHeld = false});
      send({.type = MouseUp, .x = end.x, .y = end.y, .button = 1});
      check(halves);
    }
  }

  send({.type = MouseMove, .x = center.x, .y = center.y});
  send({.type = MouseWheel, .y = 3});
  press(center, {.x = center.x - 96, .y = center.y}, 1);
  check({{.x = 0, .y = 0, .width = 6, .height = 12}, {.x = 6, .y = 0, .width = 10, .height = 12}});
  const auto frame = control("preview")->geometry();
  press({.x = center.x, .y = frame.bottom() - 6}, {.x = center.x + 60, .y = frame.bottom() - 6}, 1);
  press({.x = frame.right() - 6, .y = center.y}, {.x = frame.right() - 6, .y = center.y + 50}, 1);
  check({{.x = 0, .y = 0, .width = 6, .height = 12}, {.x = 6, .y = 0, .width = 10, .height = 12}});
  click("fit");
  press(point(6, 6), point(6, 6), 3);
  require(!control("ok")->isEnabled());
  click("horizontal");
  press(point(7, 5), point(7, 5), 1);
  check({{.x = 0, .y = 0, .width = 16, .height = 5}, {.x = 0, .y = 5, .width = 16, .height = 7}});
  click("vertical");
  press(point(6, 4), point(6, 4), 1);
  const Pieces cuts{{.x = 0, .y = 0, .width = 6, .height = 5}, {.x = 6, .y = 0, .width = 10, .height = 5}, {.x = 0, .y = 5, .width = 6, .height = 7}, {.x = 6, .y = 5, .width = 10, .height = 7}};
  check(cuts);

  click("grid");
  const Pieces grid{{.x = 0, .y = 0, .width = 8, .height = 6}, {.x = 8, .y = 0, .width = 8, .height = 6}, {.x = 0, .y = 6, .width = 8, .height = 6}, {.x = 8, .y = 6, .width = 8, .height = 6}};
  check(grid);
  const auto type = [&](const char* id, const char* value) {
    click(id);
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = value});
  };

  type("columns", "4");
  send({.type = KeyEscape});
  check(grid);
  type("rows", "3");
  send({.type = KeyEscape});
  check(grid);

  type("columns", "10");
  type("rows", "7");
  check({{.x = 0, .y = 0, .width = 10, .height = 7}, {.x = 10, .y = 0, .width = 6, .height = 7}, {.x = 0, .y = 7, .width = 10, .height = 5}, {.x = 10, .y = 7, .width = 6, .height = 5}});

  click("reset");
  check(grid);
  click("cuts");
  check(cuts);
  click("reset");
  check(halves);

  click("boxes");
  require(!control("ok")->isEnabled());
  press(point(4.5F, 5.5F), point(1.5F, 2.5F), 1);
  click("reset");
  require(!control("ok")->isEnabled());
  press(point(4.5F, 5.5F), point(1.5F, 2.5F), 1);
  press(point(3.5F, 4.5F), point(6.5F, 7.5F), 1);
  require(!control("ok")->isEnabled());
  press(point(5.5F, 2.5F), point(9.5F, 3.5F), 1);
  const Pieces boxes{{.x = 1, .y = 2, .width = 4, .height = 4}, {.x = 5, .y = 2, .width = 5, .height = 2}};
  check(boxes);
  press(point(7, 3), point(7, 3), 3);
  require(!control("ok")->isEnabled());
  press(point(5.5F, 2.5F), point(9.5F, 3.5F), 1);
  allow = true;
  check(boxes);
  report += "\n1\n2\n3\n4\n5\n6\n7\n8\n9";
  check(boxes);
  const auto* warnings = dynamic_cast<const glacier::MultiLineLabel*>(control("warnings"));
  require(warnings != nullptr && warnings->isVisible());
  const auto cursor = util::rectCenter(warnings->geometry());
  send({.type = MouseMove, .x = cursor.x, .y = cursor.y});
  send({.type = MouseWheel, .y = -3});
  require(warnings->firstVisibleLine() > 0);
  report.back() = 'X';
  check(boxes);
  allow = false;
  check(boxes);
  require(!warnings->isVisible());
  allow = true;
  check(boxes);
  click("ok");
  require(!dialog.isOpen() && accepted == 1 && !document.isModified());
  require(dialog.open(document, 1));
  dialog.layout(area);
  click("cancel");
  require(!dialog.isOpen() && accepted == 1 && !document.isModified());
  return 0;
}
