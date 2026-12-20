#include "Editor/Map/PreviewClock.hpp"
#include "Editor/Map/TilePaletteView.hpp"
#include "Editor/Map/MapTree.hpp"
#include "Editor/Map/MapViewport.hpp"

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
  tree.roots()[0].children[0].expanded = false;
  if (tree.mapIndex(2) != 2 || tree.rowForMap(0) != -1)
    return 2;
  tree.roots()[0].expanded = false;
  if (tree.mapIndex(1) != -1)
    return 3;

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
