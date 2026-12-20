#include "Editor/Map/MapTree.hpp"
#include "Editor/Map/MapViewport.hpp"

int main() {
  editor::MapTiles tiles;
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
