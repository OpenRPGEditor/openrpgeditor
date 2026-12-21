#include "Editor/Map/RegionEditor.hpp"
#include "Editor/Map/RegionTools.hpp"
#include "Editor/Project/Project.hpp"
#include <chrono>
#include <cstdio>
#define CHECK(condition)                                                                                                                                                                               \
  do {                                                                                                                                                                                                 \
    if (!(condition)) {                                                                                                                                                                                \
      std::fprintf(stderr, "RegionEditorTest:%d: %s\n", __LINE__, #condition);                                                                                                                         \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

namespace {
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
  glacier::Application app("Region editor test");
  glacier::render::Renderer renderer({.vsync = false, .initialWidth = 1200, .initialHeight = 800});
  auto theme = glacier::Theme::glacier();
  theme.metrics.transitionMs = 0;
  constexpr glacier::Rect area{0, 0, 1200, 800};
  std::error_code ec;
  const auto root = fs::temp_directory_path(ec) / std::format("ore-regions-dialog-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(root, ec));
  Fixture cleanup{root};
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
  panel.setGeometry({10, 10, 355, 89});
  int calls = 0;
  tools.polygonChanged.connect([&](bool) {
    ++calls;
  });

  auto toggle = [&](std::string_view id) {
    auto point = glacier::util::rectCenter(panel.widget(id)->geometry());
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      panel.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1});
    }
  };

  toggle("polygon");
  CHECK(overlay.enabled && calls == 1);
  tools.setPolygon(false);
  CHECK(!overlay.enabled && calls == 1);
  toggle("ids");
  toggle("edges");
  toggle("isolate");
  CHECK(!overlay.showIds && !overlay.showOutlines && overlay.showNames && overlay.isolate);
  tools.setRegion(2, map.regions);
  CHECK(panel.widget("define")->isEnabled());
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
  CHECK(fs::remove(root / "oreconfig", ec) && !dialog.open(map, 1));
  return 0;
}
