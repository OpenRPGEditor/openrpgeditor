#include "Editor/Map/RegionEditor.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/RegionOverlay.hpp"
#include "Editor/Map/RegionTools.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <format>
#include <print>
#include <source_location>
#include <string_view>
#include <system_error>

#define CHECK(condition)                                                                                                                                                                               \
  if (!passed(static_cast<bool>(condition), #condition)) {                                                                                                                                             \
    return 1;                                                                                                                                                                                          \
  }

namespace {
bool passed(bool result, std::string_view expression, std::source_location where = std::source_location::current()) {
  if (!result) {
    std::println(stderr, "RegionEditorTest:{}: {}", where.line(), expression);
  }

  return result;
}

namespace fs = std::filesystem;

struct Fixture {
  fs::path root;

  ~Fixture() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  const glacier::Application app("Region editor test");
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::OpenGL, .vsync = false, .initialWidth = 1200, .initialHeight = 800});
  auto theme = glacier::Theme::glacier();
  theme.metrics.transitionMs = 0;
  constexpr glacier::Rect area{0, 0, 1200, 800};
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-regions-dialog-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(root, ec));
  const Fixture cleanup{root};
  editor::MapState map;
  map.path = root / "data" / "Map007.json";
  map.entry.id = 7;
  map.document.reset(4, 3, {0, 1, 9, 0, 0, 2, 0, 0, 1, 2, 2, 255});
  editor::RegionEditor dialog;
  CHECK(!dialog.open(map, 1));
  CHECK(fs::create_directory(root / "oreconfig", ec) && map.reloadRegions(true));
  editor::RegionOverlay overlay;
  editor::RegionTools tools(overlay);
  CHECK(tools.ready() && !overlay.enabled);
  auto& panel = tools.widget();
  tools.setRegion(2, map.regions);
  const auto resize = [&](float width) {
    const auto height = tools.heightForWidth(width);
    panel.setGeometry({.x = 10, .y = 10, .width = width, .height = height});
    return height;
  };

  const auto wide = resize(910);
  CHECK(panel.widget("selected")->geometry().y == panel.widget("edges")->geometry().y);
  const auto standard = resize(366);
  CHECK(standard > wide && panel.widget("polygon")->geometry().y == panel.widget("edges")->geometry().y);
  CHECK(panel.widget("selected")->geometry().y < panel.widget("polygon")->geometry().y);
  CHECK(resize(240) > standard);
  CHECK(panel.widget("polygon")->geometry().y < panel.widget("edges")->geometry().y);
  for (int width = 125; width <= 850; width += 5) {
    resize(static_cast<float>(width));
    const auto bounds = panel.geometry();
    glacier::Rect previous{};
    for (const auto* id : {"selected", "define", "polygon", "isolate", "ids", "names", "edges"}) {
      const auto box = panel.widget(id)->geometry();
      CHECK(box.x >= bounds.x && box.y >= bounds.y && box.right() <= bounds.right() + 0.1F && box.bottom() <= bounds.bottom() + 0.1F);
      CHECK(box.width > 0 && box.height > 0 && (box.y >= previous.bottom() || box.x >= previous.right()));
      previous = box;
    }
  }

  resize(366);
  int calls = 0;
  tools.polygonChanged.connect([&](bool) {
    ++calls;
  });

  const auto toggle = [&](std::string_view id) {
    const auto point = glacier::util::rectCenter(panel.widget(id)->geometry());
    for (const auto type : {MouseMove, MouseDown, MouseUp}) {
      panel.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  };

  toggle("polygon");
  CHECK(overlay.enabled && calls == 1);
  resize(240);
  CHECK(overlay.enabled && calls == 1);
  resize(740);
  CHECK(overlay.enabled && calls == 1);
  tools.setPolygon(false);
  CHECK(!overlay.enabled && calls == 1);
  toggle("ids");
  toggle("edges");
  toggle("isolate");
  CHECK(!overlay.showIds && !overlay.showOutlines && overlay.showNames && overlay.isolate);
  toggle("names");
  CHECK(!overlay.showNames);
  tools.reset();
  CHECK(overlay.showIds && overlay.showOutlines && overlay.showNames && !overlay.isolate && !overlay.enabled);
  int definitions = 0;
  tools.defineRequested.connect([&] {
    ++definitions;
  });

  toggle("define");
  CHECK(definitions == 1);
  CHECK(panel.widget("define")->isEnabled());

  using glacier::Key;
  const auto press = [&](Key key) {
    return tools.handleShortcut({.type = KeyCharacter, .key = key});
  };

  CHECK(!tools.handleShortcut({.type = TextInput, .text = "p", .key = Key::P}));
  CHECK(!tools.handleShortcut({.type = KeyInput, .control = true, .key = Key::R}));
  CHECK(!tools.handleShortcut({.type = KeyCharacter, .altGr = true, .key = Key::P}));
  CHECK(!tools.handleShortcut({.type = KeyCharacter, .key = Key::X, .physicalKey = Key::P}));
  CHECK(!overlay.enabled && definitions == 1);
  panel.widget("polygon")->setVisible(false);
  CHECK(!press(Key::P) && !overlay.enabled && calls == 1);
  panel.widget("polygon")->setVisible(true);
  CHECK(press(Key::P) && overlay.enabled && calls == 2);
  CHECK(press(Key::I) && overlay.isolate);
  CHECK(press(Key::D) && !overlay.showIds);
  CHECK(press(Key::N) && !overlay.showNames);
  CHECK(press(Key::E) && !overlay.showOutlines);
  CHECK(press(Key::R) && definitions == 2);
  CHECK(tools.handleShortcut({.type = KeyInput, .physicalKey = Key::P}) && !overlay.enabled && calls == 3);
  CHECK(panel.widget("polygon")->toolTip().ends_with("(P)"));
  tools.setRegion(2, editor::RegionDefinitions{});
  CHECK(!press(Key::R) && definitions == 2);
  tools.setRegion(2, map.regions);
  tools.reset();

  auto send = [&](glacier::render::InputEvent event) {
    dialog.handle(renderer, event, area);
    dialog.layout(area);
  };

  auto click = [&](glacier::Vec2 point) {
    send({.type = MouseMove, .x = point.x, .y = point.y});
    send({.type = MouseDown, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = true});
    send({.type = MouseUp, .x = point.x, .y = point.y, .button = 1, .leftButtonHeld = false});
  };

  auto draw = [&] {
    dialog.layout(area);
    renderer.beginFrame(theme);
    dialog.render(renderer, theme);
    renderer.endFrame(false);
  };

  CHECK(dialog.open(map, 2));
  draw();
  CHECK(dialog.isOpen() && dialog.selectedRegion() == 2);
  auto* form = dynamic_cast<glacier::JsonLayout*>(dialog.children().back().get());
  CHECK(form);
  auto hit = [&](const char* id) {
    click(glacier::util::rectCenter(form->widget(id)->geometry()));
  };

  auto* table = dynamic_cast<glacier::TableView*>(form->widget("regions"));
  CHECK(table && table->rowCount() == 255 && table->cellText(1, 2) == "3");
  hit("used");
  CHECK(dialog.selectedRegion() == 2 && table->rowCount() == 4);
  hit("name");
  send({.type = TextInput, .text = "Forest"});
  CHECK(dialog.title().ends_with(" *") && map.regions.name(2).empty() && table->cellText(1, 1) == "Forest");
  hit("custom");
  CHECK(form->widget("red")->isEnabled());
  hit("red");
  send({.type = KeyUp});
  draw();
  CHECK(!map.regions.color(2));
  hit("filter");
  send({.type = TextInput, .text = "for"});
  CHECK(dialog.selectedRegion() == 2 && table->rowCount() == 1);
  send({.type = TextInput, .text = "x"});
  CHECK(!dialog.selectedRegion() && !form->widget("name")->isEnabled() && !form->widget("ok")->isEnabled());
  hit("clear");
  click(glacier::util::rectCenter(table->rowRect(2)));
  CHECK(dialog.selectedRegion() == 9);
  hit("name");
  send({.type = TextInput, .text = "Lake"});
  hit("ok");
  CHECK(!dialog.isOpen() && map.regions.name(2) == "Forest" && map.regions.name(9) == "Lake" && map.regions.color(2) == 0x9d6024u);
  CHECK(map.regions.undo() && !map.regions.isModified() && !map.regions.canUndo());
  CHECK(map.regions.redo());

  CHECK(dialog.open(map, 2));
  draw();
  const auto setChannel = [&](const char* id, const char* value) {
    hit(id);
    send({.type = KeySelectAll, .control = true});
    send({.type = TextInput, .text = value});
    draw();
  };

  const auto originalIcon = table->cellIcon(1, 0);
  setChannel("blue", "230");
  CHECK(dialog.title().ends_with(" *") && map.regions.color(2) == 0x9d6024U);
  const auto previewIcon = table->cellIcon(1, 0);
  CHECK(previewIcon != originalIcon);
  draw();
  CHECK(table->cellIcon(1, 0) == previewIcon);
  setChannel("blue", "36");
  CHECK(!dialog.title().ends_with(" *") && table->cellIcon(1, 0) == originalIcon);
  setChannel("green", "154");
  hit("cancel");
  CHECK(!dialog.isOpen() && map.regions.color(2) == 0x9d6024U);

  CHECK(dialog.open(map, 2));
  draw();
  setChannel("red", "16");
  setChannel("green", "154");
  setChannel("blue", "230");
  CHECK(map.regions.color(2) == 0x9d6024U);
  hit("ok");
  CHECK(!dialog.isOpen() && map.regions.color(2) == 0x109ae6U);
  CHECK(map.regions.undo() && map.regions.color(2) == 0x9d6024U);

  CHECK(dialog.open(map, 2));
  draw();
  hit("reset");
  CHECK(!form->widget("red")->isEnabled());
  hit("cancel");
  CHECK(!dialog.isOpen() && map.regions.color(2).has_value());
  CHECK(dialog.open(map, 1));
  draw();
  hit("filter");
  send({.type = TextInput, .text = "255"});
  CHECK(dialog.selectedRegion() == 255 && table->rowCount() == 1);
  int x = -1, y = -1;
  dialog.jumpRequested.connect([&](int a, int b) {
    x = a;
    y = b;
  });

  hit("jump");
  CHECK(x == 3 && y == 2 && !dialog.isOpen());
  CHECK(dialog.open(map, 2));
  draw();
  hit("reset");
  hit("ok");
  CHECK(!map.regions.color(2) && map.regions.name(2) == "Forest");
  CHECK(dialog.open(map, 3));
  draw();
  CHECK(!form->widget("jump")->isEnabled());
  hit("name");
  send({.type = TextInput, .text = "Stale"});
  CHECK(map.regions.setName(3, "Changed outside"));
  hit("ok");
  CHECK(dialog.isOpen() && map.regions.name(3) == "Changed outside");
  send({.type = KeyEscape});
  CHECK(dialog.open(map, 2));
  draw();
  hit("name");
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "Grove"});
  map.document.reset(4, 3, {0, 1, 9, 0, 0, 0, 0, 0, 1, 0, 2, 255});
  draw();
  CHECK(dialog.selectedRegion() == 2 && table->cellText(1, 2) == "1" && table->cellText(1, 1) == "Grove");
  hit("jump");
  CHECK(!dialog.isOpen() && x == 2 && y == 2 && map.regions.name(2) == "Grove");

  CHECK(dialog.open(map, 2));
  draw();
  CHECK(map.document.applyLayer({0, 1, 9, 0, 0, 0, 0, 0, 1, 0, 0, 255}, "Erase Grove"));
  draw();
  CHECK(table->cellText(1, 2) == "0" && !form->widget("jump")->isEnabled());
  map.document.undo();
  draw();
  CHECK(table->cellText(1, 2) == "1" && form->widget("jump")->isEnabled());
  hit("used");
  CHECK(table->rowCount() == 4);
  const auto jump = glacier::util::rectCenter(form->widget("jump")->geometry());
  send({.type = MouseDown, .x = jump.x, .y = jump.y, .button = 1});
  map.document.redo();
  send({.type = MouseUp, .x = jump.x, .y = jump.y, .button = 1});
  CHECK(dialog.isOpen() && table->rowCount() == 3 && dialog.selectedRegion() == 0 && !form->widget("jump")->isEnabled());
  hit("cancel");

  CHECK(dialog.open(map, 1));
  draw();
  hit("used");
  hit("name");
  send({.type = TextInput, .text = "Lake"});
  CHECK(table->cellText(0, 1) == "Lake");
  click(glacier::util::rectCenter(table->rowRect(1)));
  CHECK(dialog.selectedRegion() == 9);
  hit("name");
  send({.type = KeyUndo, .control = true});
  CHECK(table->cellText(1, 1) == "Lake");
  send({.type = KeySelectAll, .control = true});
  send({.type = TextInput, .text = "Pond"});
  hit("custom");
  hit("name");
  send({.type = KeyUndo, .control = true});
  CHECK(table->cellText(1, 1) == "Lake");
  send({.type = KeyRedo, .control = true});
  CHECK(table->cellText(1, 1) == "Pond");
  hit("ok");
  CHECK(!dialog.isOpen() && map.regions.name(1) == "Lake" && map.regions.name(9) == "Pond");

  CHECK(dialog.open(map, 9));
  draw();
  hit("name");
  send({.type = KeyUndo, .control = true});
  CHECK(table->cellText(8, 1) == "Pond" && !dialog.title().ends_with(" *"));
  hit("cancel");

  CHECK(fs::remove(root / "oreconfig", ec) && !dialog.open(map, 1));
  return 0;
}
