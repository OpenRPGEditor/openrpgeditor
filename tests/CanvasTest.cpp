#include "Editor/Map/MapBrowser.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapViewport.hpp"
#include "Editor/Map/PreviewClock.hpp"
#include "Editor/Map/TilePaletteView.hpp"

int main() {
  using namespace std::chrono;
  using editor::PreviewClock;
  for (int hz : {24, 30, 60, 144, 240, 3400}) {
    PreviewClock clock;
    const auto start = PreviewClock::Clock::time_point{};
    clock.reset(start);
    editor::EventGraphic event;
    event.stepping = true;
    event.animationWait = 15;
    int steps = 0;
    for (int i = 0; i <= hz * 10; ++i) {
      clock.advance(start + nanoseconds(1000000000LL * i / hz), [&] {
        ++steps;
        event.tick();
      });
      if (event.pattern != (1 + steps / 15) % 4)
        return 20;
    }
    if (clock.frame() != 600 || steps != 600)
      return 21;
  }
  for (int dir = 0; dir < 256; ++dir) {
    if (TileHelper::wallShapeToDir(TileHelper::wallDirToShape(dir)) != (dir & 0xf0))
      return 23;
  }
  if (TileHelper::floorShapeToDir(-1) || TileHelper::floorShapeToDir(48) || TileHelper::floorDirToShape(256))
    return 24;
  editor::MapTiles tiles;
  editor::TilePaletteView palette(tiles);
  for (int page = 1; page <= 5; ++page) {
    palette.selectPage(page);
    const int base = page == 5 ? 0 : (page - 1) * 256;
    if (palette.tileAt(0) != base || palette.tileAt(255) != base + 255 || palette.tileAt(256) != -1)
      return 22;
  }
  // The region palette has a blank eraser, followed by twelve repeating hues.
  if (editor::regionColor(0).a >= editor::regionColor(1).a || editor::regionColor(1).r <= editor::regionColor(1).g)
    return 25;
  for (int i = 1; i < 256; ++i) {
    if (editor::regionColor(i) != editor::regionColor(i + 12))
      return 26;
    for (int j = 1; j < 12; ++j)
      if (editor::regionColor(i) == editor::regionColor(i + j))
        return 27;
  }
  int layer = -1;
  int region = -1;
  palette.picked.connect([&](int selectedLayer, int id) {
    layer = selectedLayer;
    region = id;
  });
  // With no optional sheets only A and R remain, centered in the panel.
  palette.setGeometry({10, 20, 270, 290});
  palette.selectPage(0);
  const auto click = [&](float x, float y) { palette.handle({.type = glacier::render::InputEventType::MouseDown, .x = x, .y = y, .button = 1}, {x, y}); };
  click(169, 295);
  if (layer != 5 || region != 0)
    return 28;
  editor::MapDocument painted;
  painted.reset(8, 32, editor::MapDocument::Layer(256));
  for (int i = 0; i < 256; ++i) {
    if (i && i % 64 == 0)
      palette.handle({.type = glacier::render::InputEventType::MouseWheel, .y = -256.f / 48}, {100, 150});
    click(10 + i % 8 * 32 + 16, 20 + i % 64 / 8 * 32 + 16);
    if (layer != 5 || region != i)
      return 29;
    painted.begin(i, editor::MapDocument::Tool::Pencil, region);
    painted.commit();
    if (painted.cells()[i] != i)
      return 30;
  }
  palette.sample(0);
  click(20, 30);
  if (region != 0)
    return 31;
  painted.begin(255, editor::MapDocument::Tool::Pencil, region);
  painted.commit();
  if (painted.cells().back())
    return 32;
  painted.undo();
  if (painted.cells().back() != 255)
    return 33;

  tiles.flags.resize(8192);
  tiles.flags[2816] = 0x80;
  tiles.flags[20] = 0x90;
  if (!tiles.isTable(2816) || tiles.isTable(20) || !tiles.isUpper(20) || tiles.isUpper(2816) || tiles.isUpper(-1) || tiles.isUpper(8192))
    return 9;
  editor::Project project;
  project.title = "Fortress";
  project.maps = {{7, "Tower", 5, 2}, {5, "Castle", 0, 1}, {9, "Tower", 0, 3}};
  editor::MapTree tree;
  tree.populate(project);
  if (tree.rowLabel(0) != "Fortress" || tree.mapIndex(0) != -1 || tree.mapIndex(1) != 1 || tree.mapIndex(2) != 0)
    return 1;
  const auto& root = tree.roots().front();
  if (root.icon.isNull() || root.children[0].icon.isNull() || root.icon == root.children[0].icon || root.children[0].icon != root.children[0].children[0].icon)
    return 34;
  tree.setGeometry({0, 0, 300, 110});
  if (!tree.handleClick({48, tree.rowRect(1).y + 10}) || tree.mapIndex(tree.selectedRow()) != 1 || !root.children[0].expanded)
    return 35;
  if (!tree.handleClick({29, tree.rowRect(1).y + 10}) || root.children[0].expanded)
    return 36;
  if (tree.mapIndex(2) != 2 || tree.rowForMap(0) != -1)
    return 2;
  tree.roots()[0].expanded = false;
  if (tree.mapIndex(1) != -1)
    return 3;

  // Sparse IDs, saved folding, and the active map must agree with the
  // project order even when the first array entry is deep in the hierarchy.
  project.maps = {{1, "Hidden", 425, 211}, {425, "Villa", 355, 210}, {19, "Game Start", 0, 1}, {355, "Island", 0, 209}, {117, "Select", 19, 2}};
  for (auto& map : project.maps)
    map.expanded = false;
  project.editMapId = 42;
  if (project.initialMapIndex() != 2)
    return 37;
  project.editMapId = 425;
  const int index = project.initialMapIndex();
  project.revealMap(index);
  tree.populate(project);
  tree.setSelectedRow(tree.rowForMap(index));
  if (index != 1 || tree.selectedRow() != 3 || tree.rowLabel(1) != "Game Start" || tree.rowLabel(2) != "Island" || tree.rowLabel(3) != "Villa" || tree.rowCount() != 4 || tree.rowForMap(0) != -1 ||
      tree.rowForMap(4) != -1 || tree.mapIndex(3) != 1)
    return 38;
  editor::MapBrowser maps(project);
  if (!maps.ready())
    return 39;
  maps.widget().setGeometry({0, 0, 355, 380});
  int opened = -1;
  maps.mapRequested.connect([&](int next) {
    opened = next;
    maps.select(next);
  });
  maps.open(index);
  using enum glacier::render::InputEventType;
  if (!maps.handle({.type = KeyFind}) || !maps.handle({.type = TextInput, .text = "sELEct"}) || maps.tree().rowCount() != 3 || maps.tree().rowLabel(1) != "Game Start" ||
      maps.tree().rowLabel(2) != "Select" || opened != -1 || project.maps[2].expanded)
    return 40;
  if (!maps.handle({.type = KeyFindNext}) || opened != 4)
    return 41;
  if (!maps.handle({.type = KeyEscape}) || maps.filtering() || maps.tree().mapIndex(maps.tree().selectedRow()) != 4 || !project.maps[2].expanded || project.maps[1].expanded)
    return 42;
  maps.find();
  maps.handle({.type = TextInput, .text = "xyz123"});
  if (maps.tree().mapIndex(1) != -1 || !maps.handle({.type = KeyEnter}) || opened != 4)
    return 43;
  maps.handle({.type = KeyDelete});
  maps.handle({.type = TextInput, .text = "425"});
  if (!maps.handle({.type = KeyEnter}) || opened != 1)
    return 44;
  maps.handle({.type = KeyDelete});
  maps.handle({.type = TextInput, .text = "i"});
  if (!maps.handle({.type = KeyFindNext, .shift = true}) || opened != 3)
    return 45;
  editor::MapViewport viewport;
  viewport.layout({10, 20, 1014, 814}, 51 * 48, 50 * 48);
  glacier::render::InputEvent event{};
  using enum glacier::render::InputEventType;
  event.type = MouseWheel;
  event.y = -1;
  if (viewport.handle(event, {0, 0}) || !viewport.handle(event, {30, 30}) || viewport.origin().y != -28)
    return 4;
  event.shift = true;
  for (int i = 0; i < 10000; ++i)
    viewport.handle(event, {30, 30});
  if (viewport.origin().x != 10 - (51 * 48 - 1000))
    return 5;
  event.type = MouseDown;
  event.button = 1;
  event.x = 1018;
  event.y = 60;
  if (!viewport.handle(event, {}))
    return 6;
  event.type = MouseMove;
  event.y = 2000;
  viewport.handle(event, {});
  event.type = MouseUp;
  viewport.handle(event, {});
  if (viewport.origin().y != 20 - (50 * 48 - 800))
    return 7;
  viewport.layout({10, 20, 1014, 814}, 100, 100);
  return viewport.origin().x == 10 && viewport.origin().y == 20 ? 0 : 8;
}
