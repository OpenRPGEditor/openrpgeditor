#include "Editor/Map/RegionOverlay.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void check(bool result, std::source_location where = std::source_location::current()) {
  if (!result) {
    std::fprintf(stderr, "Polygon failure at line %u\n", where.line());
    std::exit(1);
  }
}

void outlines() {
  editor::MapDocument map;
  editor::RegionPolygon model;
  map.reset(3, 3, {1, 1, 1, 1, 0, 1, 1, 1, 1});
  check(model.update(map) && !model.update(map));
  check(model.rings().size() == 2 && model.rings()[0].area == 9 && model.rings()[1].area == -1 && model.rings()[1].hole());
  check(model.edges(4) == 0 && model.edges(0) == 9);
  map.reset(2, 2, {1, 2, 2, 1});
  check(model.update(map) && model.rings().size() == 4);
  for (auto ring : model.rings()) {
    check(ring.area == 1 && model.vertices(ring).size() == 4);
  }

  map.reset(3, 3, {0, 3, 3, 3, 0, 3, 3, 3, 3});
  check(model.update(map) && model.rings().size() == 2);
  // Exercise every possible 4x4 bitmap, including diagonal kisses and
  // pinched holes. Winding-weighted rasterization must recover every cell.
  for (unsigned mask = 0; mask < 65536; ++mask) {
    editor::MapDocument::Layer layer(16);
    for (int i = 0; i < 16; ++i) {
      layer[i] = (mask >> i) & 1;
    }

    map.reset(4, 4, layer);
    check(model.update(map));
    std::array<int, 16> restored{};
    for (auto ring : model.rings()) {
      auto vertices = model.vertices(ring);
      check(vertices.size() >= 4 && ring.area != 0);
      std::array<bool, 25> seen{};
      for (auto point : vertices) {
        check(point.x >= 0 && point.x <= 4 && point.y >= 0 && point.y <= 4);
        check(!std::exchange(seen[point.y * 5 + point.x], true));
      }

      int64_t area = 0;
      for (auto span : editor::RegionPolygon::rasterize(vertices, 4, 4)) {
        area += span.end - span.first;
        for (int x = span.first; x < span.end; ++x) {
          restored[span.y * 4 + x] += ring.hole() ? -1 : 1;
        }
      }

      check(area == std::abs(ring.area));
    }

    check(std::ranges::equal(layer, restored));
  }
}

void gestures(float tile) {
  using enum glacier::render::InputEventType;
  editor::MapDocument map;
  map.reset(10, 7, editor::MapDocument::Layer(70));
  editor::RegionOverlay tool;
  editor::RegionPolygon model;
  check(model.update(map) && model.rings().empty());
  const glacier::Rect view{15, 12, 550, 420};
  const glacier::Vec2 origin{view.x - tile, view.y - tile};
  int brush = 218;
  auto send = [&](glacier::render::InputEventType type, int x = 0, int y = 0, int button = 1, int clicks = 1) {
    glacier::render::InputEvent event{.type = type};
    event.x = origin.x + x * tile;
    event.y = origin.y + y * tile;
    event.button = button;
    event.clicks = clicks;
    return tool.handle(event, map, brush, view, origin, tile);
  };

  check(!send(MouseDown, 2, 2));
  tool.enabled = true;
  check(!send(MouseDown, 0, 0) && !send(MouseDown, 12, 5));
  check(send(MouseDown, 2, 2) && send(MouseDown, 5, 2) && send(MouseMove, 5, 5));
  check(!tool.preview().empty() && tool.points().size() == 2 && !map.canUndo() && !map.isModified());
  check(send(MouseDown, 5, 5) && send(KeyBackspace) && tool.points().size() == 2);
  check(send(MouseDown, 5, 5) && send(MouseDown, 3, 4, 3) && tool.points().size() == 2);
  check(send(MouseDown, 5, 5) && send(MouseDown, 2, 5) && send(MouseDown, 2, 2));
  check(!tool.active() && map.canUndo() && std::ranges::count(map.cells(), brush) == 9 && map.cells()[22] == brush);
  check(model.update(map) && model.rings().size() == 1 && model.rings().front().area == 9);
  map.undo();
  check(!map.canUndo() && !map.isModified() && model.update(map) && model.rings().empty());
  map.redo();
  check(map.isModified() && model.update(map) && model.rings().size() == 1);
  brush = 0;
  send(MouseDown, 2, 2);
  send(MouseDown, 5, 2);
  send(MouseDown, 5, 5);
  send(MouseDown, 2, 5);
  send(KeyEnter);
  check(!map.isModified() && map.canUndo());
  map.undo();
  check(map.cells()[22] == 218);
  send(MouseDown, 2, 2);
  send(MouseDown, 5, 2);
  send(MouseDown, 5, 5, 1, 2);
  check(!tool.active() && map.cells()[24] == 0);
  map.undo();
  check(map.cells()[24] == 218);
  send(MouseDown, 2, 2);
  send(MouseDown, 5, 2);
  send(KeyEscape);
  check(!tool.active() && map.canRedo());
  send(MouseDown, 3, 3);
  send(FocusLost);
  check(!tool.active());
  map.begin(22, editor::MapDocument::Tool::Pencil, 17);
  check(model.update(map) && map.cells()[22] == 17);
  map.cancel();
  check(model.update(map) && map.cells()[22] == 218);
}

void translation() {
  using enum glacier::render::InputEventType;
  editor::MapDocument map;
  // A ring surrounds ID 4. A second ID 7 touches only at the corner.
  // The destination overlaps the source and already contains IDs 8 and 5.
  const editor::MapDocument::Layer original{0, 0, 0, 0, 0, 0, 0, 0, 7, 7, 7, 0, 8, 0, 0, 7, 4, 7, 5, 0, 0, 0, 7, 7, 7, 0, 0, 0, 0, 0, 0, 0, 7, 0, 0};
  map.reset(7, 5, original);
  editor::RegionOverlay tool;
  const glacier::Rect view{4, 6, 340, 240};
  const glacier::Vec2 origin{-44, -42};
  auto send = [&](glacier::render::InputEventType type, float x = 1.5f, float y = 1.5f, bool held = true) {
    glacier::render::InputEvent e{.type = type};
    e.x = origin.x + x * 48;
    e.y = origin.y + y * 48;
    e.button = 1;
    e.leftButtonHeld = held;
    return tool.handle(e, map, 22, view, origin, 48);
  };

  check(!tool.enabled && !send(MouseDown));
  map.begin(8, editor::MapDocument::Tool::Pencil, 16);
  check(!send(MouseUp));
  map.commit();
  check(map.cells()[8] == 16 && std::ranges::count(map.cells(), 16) == 1);
  map.undo();
  check(map.cells() == original);
  tool.enabled = true;
  tool.showOutlines = false;
  check(send(MouseDown) && send(MouseMove, 4.5f) && tool.moving());
  auto* preview = tool.translation();
  check(preview->offset() == editor::RegionPoint{3, 0} && preview->at(map, 5, 2) == 0 && preview->at(map, 4, 2) == 7);
  check(send(MouseMove, 3.5f));
  check(preview->at(map, 1, 1) == 0 && preview->at(map, 3, 1) == 7 && preview->at(map, 5, 1) == 7);
  check(preview->at(map, 4, 2) == 5 && preview->at(map, 2, 2) == 4 && preview->at(map, 4, 4) == 7);
  check(original == map.cells() && !map.canUndo());
  check(send(MouseUp, 3.5f) && !tool.active() && map.canUndo());
  auto moved = map.cells();
  check(moved[8] == 0 && moved[10] == 7 && moved[12] == 7 && moved[18] == 5 && moved[16] == 4 && moved[32] == 7);
  check(std::ranges::count(moved, 7) == 9);
  map.undo();
  check(!map.canUndo() && map.cells() == original);
  map.redo();
  check(map.cells() == moved);
  map.undo();
  for (auto cancel : {KeyEscape, FocusLost, MouseMove}) {
    check(send(MouseDown) && send(MouseMove, 6.5f, 8.5f));
    check(tool.translation()->offset() == editor::RegionPoint{3, 1});
    check(send(cancel, 3.5f, 1.5f, false));
    check(!tool.active() && map.cells() == original && map.canRedo());
  }

  check(send(MouseDown) && send(MouseMove, -100, -100) && send(MouseUp, -100, -100));
  check(map.cells()[0] == 7 && map.cells()[16] == 7 && map.cells()[32] == 7);
  check(std::ranges::count(map.cells(), 7) == 9);
  map.undo();
  check(map.cells() == original);
  check(send(MouseDown) && send(MouseMove, 4, 3));
  map.applyStroke({{1, 9}}, "external");
  check(send(MouseUp, 4, 3) && !tool.active() && map.cells()[1] == 9 && map.cells()[8] == 7);
  map.undo();
  check(map.cells() == original);
  tool.isolate = true;
  check(send(MouseDown) && send(MouseMove, 3.5f) && !tool.moving());
  tool.cancel();
}

void regionHistory() {
  using Document = editor::MapDocument;
  constexpr int width = 513;
  constexpr int height = 3;
  Document map;
  const Document::Layer original(static_cast<std::size_t>(width) * height, 7);
  map.reset(width, height, original);
  map.applyStroke({{0, 1}, {map.count - 1, 2}}, "Corners");
  const auto corners = map.cells();
  map.begin(width, Document::Tool::Fill, 3);
  map.commit();
  const auto filled = map.cells();
  map.checkpoint();

  auto mixed = original;
  for (int index = 0; index < map.count; index += 2) {
    mixed.at(index) = 11;
  }

  check(map.applyLayer(mixed, "Replace"));
  for (int pass = 0; pass < 2; ++pass) {
    map.undo();
    check(!map.isModified() && map.cells() == filled && map.redoText() == "Replace");
    map.undo();
    check(map.isModified() && map.cells() == corners && map.undoText() == "Corners");
    map.undo();
    check(map.cells() == original && !map.canUndo());
    map.redo();
    check(map.cells() == corners && map.undoText() == "Corners");
    map.redo();
    check(!map.isModified() && map.cells() == filled);
    map.redo();
    check(map.isModified() && map.cells() == mixed && !map.canRedo());
  }
}

void cacheAndSnap() {
  using enum glacier::render::InputEventType;
  editor::MapDocument map;
  map.reset(12, 11, editor::MapDocument::Layer(132));
  editor::RegionOverlay overlay;
  overlay.enabled = true;
  editor::RegionPolygon cache;
  check(cache.update(map) && !cache.update(map));
  const glacier::Rect view{3, 2, 530, 410};
  const glacier::Vec2 origin{-7.75f, -13.125f};
  auto send = [&](glacier::render::InputEventType type, float x, float y, float tile) {
    glacier::render::InputEvent e{.type = type};
    e.button = 1;
    e.x = origin.x + x * tile;
    e.y = origin.y + y * tile;
    check(overlay.handle(e, map, 8, view, origin, tile));
  };

  send(MouseDown, 2.49f, 1.51f, 27.125f);
  send(MouseDown, 7.8f, 2.3f, 27.125f);
  send(MouseMove, 6.88f, 7.84f, 33.75f);
  check(overlay.preview().size() > 0);
  const auto* spans = overlay.preview().data();
  send(MouseMove, 7.4f, 8.49f, 33.75f);
  check(overlay.preview().data() == spans);
  send(MouseDown, 7.1f, 7.88f, 33.75f);
  const std::array<editor::RegionPoint, 3> triangle{{{2, 2}, {8, 2}, {7, 8}}};
  check(std::ranges::equal(overlay.points(), triangle));
  check(std::ranges::equal(overlay.preview(), editor::RegionPolygon::rasterize(triangle, 12, 11)));
  check(!cache.update(map));
  send(KeyEnter, 0, 0, 33.75f);
  check(cache.update(map) && cache.rings().size() == 1);
  auto points = cache.vertices(cache.rings()[0]);
  map.checkpoint();
  check(!cache.update(map) && points.data() == cache.vertices(cache.rings()[0]).data());
  check(!editor::RegionPolygon::paint(map, triangle, 8) && !cache.update(map));
  map.undo();
  check(cache.update(map) && cache.rings().empty());
  map.redo();
  check(cache.update(map) && cache.rings().size() == 1);
  // Copy assignment can reuse the layer allocation with the same dimensions.
  editor::MapDocument other;
  other.reset(12, 11, editor::MapDocument::Layer(132, 11));
  map = other;
  check(cache.update(map) && cache.rings().front().area == 132);
  map.applyStroke({{0, 11}, {-1, 0}, {map.count, 0}}, "Unchanged");
  check(!cache.update(map));

  using Tool = editor::MapDocument::Tool;
  for (const auto tool : {Tool::Pencil, Tool::Rectangle, Tool::Fill}) {
    map.begin(0, tool, 11);
    check(!cache.update(map));
    map.drag(map.count - 1);
    check(!cache.update(map));
    map.cancel();
    check(!cache.update(map) && !map.canUndo() && !map.isModified());
  }

  map.begin(0, Tool::Rectangle, 7);
  check(cache.update(map));
  map.drag(1);
  check(cache.update(map));
  map.drag(1);
  check(!cache.update(map));
  map.drag(0);
  check(cache.update(map) && map.cells().at(1) == 11);
  map.cancel();
  check(cache.update(map) && !map.isModified());

  map.begin(13, Tool::Rectangle, 7);
  map.drag(0);
  check(cache.update(map) && map.cells().front() == 7);
  map.drag(26);
  check(cache.update(map) && map.cells().front() == 11 && map.cells().at(26) == 7);
  map.commit();
  map.undo();
  check(cache.update(map) && !map.isModified());
  map.begin(0, Tool::Fill, 11);
  map.commit();
  check(!cache.update(map) && map.canRedo());
  map.redo();
  check(cache.update(map) && map.cells().at(26) == 7);
  map.undo();
  check(cache.update(map));

  map.applyStroke({{21, 0}}, "erase");
  check(cache.update(map) && cache.rings().size() == 2);
  map.reset(12, 11, editor::MapDocument::Layer(132));
  check(cache.update(map) && cache.rings().empty());
}

void editIslands(float tile) {
  using enum glacier::render::InputEventType;
  editor::MapDocument map;
  constexpr int w = 14, h = 12;
  editor::MapDocument::Layer original(w * h);
  for (int y = 2; y < 7; ++y) {
    for (int x = 2; x < 7; ++x) {
      original[y * w + x] = 7;
    }
  }

  for (int y = 7; y < 10; ++y) {
    for (int x = 7; x < 10; ++x) {
      original[y * w + x] = 7;
    }
  }

  original[4 * w + 4] = 5;
  original[3 * w + 10] = 7;
  original[4 * w + 11] = 9;
  map.reset(w, h, original);
  editor::RegionOverlay tool;
  tool.enabled = true;
  const glacier::Vec2 origin{4.25f, 7.5f};
  const glacier::Rect view{0, 0, origin.x + w * tile, origin.y + h * tile};
  auto send = [&](glacier::render::InputEventType type, float x = 0, float y = 0, bool shift = false) {
    glacier::render::InputEvent e{.type = type, .x = origin.x + x * tile, .y = origin.y + y * tile, .button = 1, .shift = shift};
    check(tool.handle(e, map, 7, view, origin, tile));
  };

  auto undo = [&] {
    const auto result = map.cells();
    check(!tool.active() && map.canUndo() && map.isModified());
    map.undo();
    check(!map.canUndo() && map.cells() == original);
    map.redo();
    check(map.cells() == result);
    map.undo();
  };

  // Drag the island that touches another only at its north-west corner.
  send(MouseDown, 8.5f, 8.5f);
  send(MouseMove, 10.5f, 7.5f);
  send(MouseUp, 10.5f, 7.5f);
  check(map.cells()[7 * w + 7] == 0 && map.cells()[6 * w + 6] == 7 && map.cells()[6 * w + 11] == 7);
  check(map.cells()[4 * w + 4] == 5 && map.cells()[3 * w + 10] == 7);
  undo();
  // The short edge pip moves just this side. Other islands keep their cells.
  send(MouseDown, 4.5f, 2);
  check(tool.reshaping());
  send(MouseMove, 5.5f, 1.51f);
  check(tool.reshape()->at(map, 3, 1) == 0);
  send(MouseMove, 5.5f, 1.49f);
  check(tool.reshape()->at(map, 3, 1) == 7 && map.cells() == original);
  send(MouseUp, 5.5f, 1);
  check(std::ranges::count(map.cells(), 7) == std::ranges::count(original, 7) + 5);
  check(map.cells()[4 * w + 4] == 5 && map.cells()[3 * w + 10] == 7);
  undo();
  for (auto p : std::array<editor::RegionPoint, 4>{{{2, 2}, {7, 2}, {7, 7}, {2, 7}}}) {
    send(MouseDown, p.x, p.y);
    check(tool.reshaping());
    send(MouseMove, p.x == 2 ? 4 : 5, p.y == 2 ? 4 : 5);
    check(map.cells() == original);
    send(KeyEscape);
    check(map.cells() == original && !tool.active() && !map.canUndo());
  }

  send(MouseDown, 7.f + 2.f / tile, 7.f + 2.f / tile);
  check(tool.reshaping());
  send(MouseUp, 8.f + 2.f / tile, 8.f + 2.f / tile);
  check(map.cells()[6 * w + 6] == 7 && map.cells()[7 * w + 7] == 0);
  undo();
  send(MouseDown, 2, 2);
  send(MouseMove, 4, 4);
  send(MouseUp, 4, 4);
  check(map.cells()[2 * w + 2] == 0 && map.cells()[4 * w + 4] == 5 && map.cells()[7 * w + 7] == 7);
  undo();
  // Shift selection is clipped to the original island, including when the
  // rectangle crosses diagonal contacts, another island of ID 7 and a hole.
  send(MouseDown, 5.5f, 5.5f, true);
  send(MouseMove, 10.5f, 10.5f, true);
  send(MouseUp, 10.5f, 10.5f);
  check(tool.selecting() && tool.selection()->covers(5, 5) && tool.selection()->covers(6, 6) && !tool.selection()->covers(7, 7));
  send(MouseDown, 6.5f, 6.5f);
  send(MouseMove, 11.5f, 4.5f);
  check(tool.moving() && map.cells() == original);
  send(MouseUp, 11.5f, 4.5f);
  check(map.cells()[5 * w + 5] == 0 && map.cells()[6 * w + 6] == 0 && map.cells()[7 * w + 7] == 7 && map.cells()[5 * w + 4] == 7);
  check(map.cells()[4 * w + 11] == 7 && map.cells()[3 * w + 10] == 7);
  undo();
  send(MouseDown, 2.5f, 2.5f, true);
  send(MouseUp, 3.5f, 3.5f);
  send(KeyEscape);
  check(!tool.active() && !map.canUndo());
  send(MouseDown, 2, 2);
  map.applyStroke({{3, 1}}, "External");
  send(MouseUp, 3, 3);
  check(map.cells()[3] == 1 && !tool.active() && map.cells()[2 * w + 2] == 7);
  map.undo();
  check(map.cells() == original);
}

void large() {
  editor::MapDocument map;
  editor::RegionPolygon model;
  constexpr int w = 2048, h = 1024;
  map.reset(w, h, editor::MapDocument::Layer(w * h));
  const std::array<editor::RegionPoint, 6> polygon{{{-10, -10}, {w + 10, -10}, {w, 10}, {4, 10}, {4, h}, {-10, h}}};
  check(!editor::RegionPolygon::paint(map, polygon, -1) && !editor::RegionPolygon::paint(map, polygon, 256));
  check(editor::RegionPolygon::paint(map, polygon, 255));
  check(!editor::RegionPolygon::paint(map, polygon, 255));
  check(model.update(map) && model.rings().size() == 1 && model.rings()[0].area == 10 * w + (h - 10) * 4);
  check(model.vertices(model.rings().front()).size() == 6);
  for (int i = 0; i < 1000; ++i) {
    check(!model.update(map));
  }

  map.undo();
  check(!map.canUndo() && !map.isModified());
}
} // namespace

int main() {
  outlines();
  for (float tile : {12.f, 24.5f, 48.f, 84.f}) {
    gestures(tile);
  }

  for (float tile : {12.f, 24.5f, 48.f, 84.f}) {
    editIslands(tile);
  }

  large();
  translation();
  regionHistory();
  cacheAndSnap();
}
