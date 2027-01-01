#include "Database/TilePainter.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapPaintInput.hpp"
#include "Editor/Map/PluginBrush.hpp"
#include "Editor/Map/Tilemap/TilePainter.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

#include <array>
#include <initializer_list>
#include <utility>

namespace {
using editor::MapDocument;
using editor::TilePainter;
using Mode = TilePainter::Mode;
using Tool = MapDocument::Tool;
using Cell = std::array<int, 5>;
constexpr int A1 = TileHelper::TILE_ID_A1;
constexpr int A2 = TileHelper::TILE_ID_A2;
constexpr int A3 = TileHelper::TILE_ID_A3;
constexpr int A5 = TileHelper::TILE_ID_A5;

struct Fixture {
  std::array<MapDocument, 5> layers;
  TilePainter painter{layers};

  Fixture(int width, int height, Cell values = {}) {
    for (int layerIndex = 0; layerIndex < 5; ++layerIndex) {
      layers.at(layerIndex).reset(width, height, MapDocument::Layer(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), values.at(layerIndex)));
    }

    painter.reset();
  }

  void put(int layerIndex, std::initializer_list<std::uint16_t> values) {
    layers.at(layerIndex).reset(layers.at(layerIndex).width, layers.at(layerIndex).height, MapDocument::Layer(values));
    painter.reset();
  }

  [[nodiscard]] Cell cell(int index) const {
    Cell result{};
    for (int layerIndex = 0; layerIndex < 5; ++layerIndex) {
      result.at(layerIndex) = layers.at(layerIndex).cells().at(index);
    }

    return result;
  }

  bool draw(int index, int value, bool exact = false) {
    painter.setBrush(value);
    return painter.begin(index, Tool::Pencil, exact) && painter.commit();
  }
};

int automatic() {
  Fixture map(2, 1, {A2, 0, 0, 0, 0});
  map.put(2, {0, 6});
  auto& painter = map.painter;
  if (painter.mode() != Mode::Automatic || !map.draw(0, 1) || map.cell(0) != Cell{A2, 0, 0, 1, 0}) {
    return 1;
  }

  if (!map.draw(0, 2) || map.cell(0) != Cell{A2, 0, 1, 2, 0} || !map.draw(0, 3) || map.cell(0) != Cell{A2, 0, 2, 3, 0}) {
    return 2;
  }

  if (map.draw(0, 3) || !map.draw(0, 0) || map.cell(0) != Cell{A2, 0, 0, 0, 0} || !painter.undo() || map.cell(0) != Cell{A2, 0, 2, 3, 0}) {
    return 3;
  }

  // A no-op leaves redo intact. The next changed gesture replaces it.
  if (map.draw(0, 3) || !painter.canRedo() || !map.draw(1, 1) || painter.canRedo() || map.cell(1) != Cell{A2, 0, 0, 1, 0}) {
    return 4;
  }

  Fixture ground(3, 3, {A5, 8, 9, 10, 0x400a});
  for (const int kind : {1, 2, 3}) {
    const int tile = A1 + (48 * kind);
    if (!ground.draw(4, tile, true) || ground.cell(4) != Cell{A1, tile, 0, 0, 0x400a}) {
      return 5;
    }
  }

  if (!ground.draw(4, A2 + 48, true) || ground.cell(4) != Cell{A2 + 48, 0, 0, 0, 0x400a}) {
    return 6;
  }

  ground.painter.setWorld(true);
  for (const int column : {1, 3}) {
    const int tile = A2 + (48 * (8 + column));
    if (!ground.draw(4, tile, true) || ground.cell(4) != Cell{tile - 48, tile, 0, 0, 0x400a}) {
      return 7;
    }
  }

  for (const bool world : {true, false}) {
    ground.painter.setWorld(world);
    const int index = world ? 5 : 6;
    const int overlay = A2 + (4 * 48);
    if (!ground.draw(index, overlay) || ground.cell(index).at(0) != A5 || !TileHelper::isSameKindTile(ground.cell(index).at(1), overlay) || ground.cell(index).at(2) != 0 ||
        ground.cell(index).at(3) != 0 || ground.cell(index).at(4) != 0x400a) {
      return 8;
    }
  }

  return 0;
}

int autotiles() {
  Fixture map(3, 3, {0, 2, 3, 4, 0x800a});
  auto& painter = map.painter;
  const auto original = map.cell(4);
  if (!map.draw(4, A1) || map.cell(4) != Cell{2094, 0, 0, 0, 0x8000}) {
    return 10;
  }

  const auto isolated = map.cell(4);
  if (!map.draw(5, A1) || map.cell(4).at(0) == isolated.at(0)) {
    return 11;
  }

  const auto joined = map.cell(4);
  if (!painter.undo() || map.cell(4) != isolated || !painter.redo() || map.cell(4) != joined || !painter.undo() || !painter.undo() || map.cell(4) != original || painter.isModified()) {
    return 12;
  }

  if (!map.draw(4, A1 + 23, true) || !map.draw(5, A1, true) || map.cell(4) != Cell{A1 + 23, 0, 0, 0, 0x800a}) {
    return 13;
  }

  // A second wall tile casts its shadow on adjacent ground. Undo restores
  // both the wall and all the low and high bits of the original shadow.
  Fixture wall(3, 3, {0, 0, 0, 0, 0xa00a});
  wall.put(0, {A3, 0, 0, 0, A5, 0, 0, 0, 0});
  if (!wall.draw(3, A3) || wall.cell(4).at(4) != 0xa005 || !wall.painter.undo() || wall.cell(4).at(4) != 0xa00a || wall.cell(0).at(0) != A3 || wall.painter.isModified()) {
    return 14;
  }

  Fixture rectangle(5, 5);
  auto& brush = rectangle.painter;
  brush.setBrush(A1);
  if (!brush.begin(6, Tool::Rectangle) || !brush.drag(18) || rectangle.cell(12).at(0) != A1 || !brush.drag(6) || rectangle.cell(6).at(0) != 2094 || rectangle.cell(12).at(0) != 0 || !brush.cancel() ||
      brush.isModified()) {
    return 15;
  }

  if (!brush.stamp({{6, A1}, {18, A1}}, "Separate") || rectangle.cell(6).at(0) != 2094 || rectangle.cell(18).at(0) != 2094 || rectangle.cell(12).at(0) != 0 || !brush.undo() || brush.isModified()) {
    return 16;
  }

  return 0;
}

int selectedLayers() {
  const Cell original{1, 2, 3, 4, 0x400a};
  for (int layerIndex = 0; layerIndex < 4; ++layerIndex) {
    Fixture map(3, 3, original);
    auto& painter = map.painter;
    painter.setMode(static_cast<Mode>(layerIndex + 1));
    Cell expected = original;
    expected.at(layerIndex) = 2094;
    if (!map.draw(4, A1) || map.cell(4) != expected) {
      return 20;
    }

    expected.at(layerIndex) = 5;
    if (!map.draw(4, 5) || map.cell(4) != expected) {
      return 21;
    }

    expected.at(layerIndex) = 0;
    if (!map.draw(4, 0) || map.cell(4) != expected || !painter.undo() || !painter.begin(4, Tool::Eraser) || !painter.commit() || map.cell(4) != expected) {
      return 22;
    }
  }

  Fixture map(2, 1);
  map.put(0, {A5, 100});
  map.put(1, {42, 8});
  map.put(2, {6, 9});
  map.put(3, {7, 10});
  map.put(4, {0x4005, 0x400f});
  auto& painter = map.painter;
  painter.setMode(Mode::Layer3);
  if (painter.sample(0) != 6) {
    return 23;
  }

  painter.setMode(Mode::Automatic);
  if (!painter.begin(1, Tool::Pencil) || !painter.commit() || map.cell(1) != Cell{100, 8, 6, 10, 0x400f} || !painter.undo()) {
    return 24;
  }

  if (painter.sample(0) != 42 || !painter.begin(1, Tool::Pencil) || !painter.commit() || map.cell(1) != Cell{A5, 42, 6, 7, 0x400f} || !painter.undo()) {
    return 25;
  }

  painter.setMode(Mode::Layer4);
  if (!painter.begin(1, Tool::Pencil) || !painter.commit() || map.cell(1) != Cell{100, 8, 9, 42, 0x400f} || !painter.undo()) {
    return 26;
  }

  painter.setMode(Mode::Automatic);
  if (!map.draw(1, 42) || map.cell(1) != Cell{100, 8, 10, 42, 0x400f}) {
    return 27;
  }

  map.put(1, {0, 0});
  if (painter.sample(0) != A5 || painter.sample(-1) != -1 || painter.brush() != A5) {
    return 28;
  }

  return 0;
}

int previews() {
  Fixture map(3, 3, {A5, 1, 2, 3, 10});
  auto& painter = map.painter;
  painter.setBrush(7);
  if (!painter.begin(8, Tool::Rectangle) || !painter.drag(0) || !painter.editing() || !painter.isModified() || map.cell(0) != Cell{A5, 1, 3, 7, 10}) {
    return 30;
  }

  if (!painter.drag(4) || map.cell(0) != Cell{A5, 1, 2, 3, 10} || map.cell(4) != Cell{A5, 1, 3, 7, 10} || !painter.cancel() || painter.isModified() || painter.canUndo()) {
    return 31;
  }

  painter.setMode(Mode::Layer2);
  if (!painter.begin(0, Tool::Rectangle) || !painter.drag(8) || !painter.drag(4) || !painter.commit() || map.cell(3) != Cell{A5, 7, 2, 3, 10} || map.cell(5) != Cell{A5, 1, 2, 3, 10} ||
      !painter.undo() || painter.isModified()) {
    return 32;
  }

  painter.setMode(Mode::Automatic);
  if (!painter.begin(0, Tool::Eraser) || !painter.drag(8) || !painter.drag(0) || !painter.commit()) {
    return 33;
  }

  for (int i = 0; i < 9; ++i) {
    if (map.cell(i) != Cell{A5, 1, 2, i % 4 == 0 ? 0 : 3, 10}) {
      return 34;
    }
  }

  if (!painter.undo() || painter.isModified() || painter.canUndo() || !painter.begin(0, Tool::Pencil) || !painter.drag(2) || !painter.drag(0) || !painter.commit() ||
      map.cell(1) != Cell{A5, 1, 3, 7, 10} || painter.canRedo()) {
    return 35;
  }

  return 0;
}

int fills() {
  Fixture map(3, 2);
  map.put(0, {A2, A2 + 1, 0, A2 + 2, A2 + 3, A2 + 4});
  map.put(3, {1, 1, 1, 2, 2, 1});
  map.put(4, {0, 0x800a, 3, 4, 5, 6});
  auto& painter = map.painter;
  painter.setBrush(4);
  if (!painter.begin(0, Tool::Fill) || painter.drag(5) || !painter.commit() || map.layers.at(3).cells() != MapDocument::Layer{4, 4, 1, 2, 2, 1} || map.cell(1).at(4) != 0x800a || !painter.undo() ||
      painter.isModified()) {
    return 40;
  }

  painter.setMode(Mode::Layer1);
  painter.setBrush(A5);
  if (!painter.begin(0, Tool::Fill) || !painter.commit() || map.layers.at(0).cells() != MapDocument::Layer{A5, A5, 0, A5, A5, A5} || map.cell(4) != Cell{A5, 0, 0, 2, 5}) {
    return 41;
  }

  // The last cell of the first row is not adjacent to the start of the next.
  map.put(0, {7, 7, 8, 8, 7, 7});
  if (!painter.begin(2, Tool::Fill) || !painter.commit() || map.layers.at(0).cells() != MapDocument::Layer{7, 7, A5, 8, 7, 7}) {
    return 42;
  }

  // The central row joins three branches. The isolated corner touches only diagonally.
  Fixture branches(6, 3);
  const std::initializer_list<std::uint16_t> original{1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1};
  const MapDocument::Layer after{4, 0, 4, 0, 4, 0, 4, 4, 4, 4, 4, 0, 4, 0, 4, 0, 0, 1};
  branches.put(0, original);
  const MapDocument::Layer before(original);
  auto& brush = branches.painter;
  brush.setMode(Mode::Layer1);
  brush.setBrush(4);
  const auto& cells = branches.layers.at(0).cells();
  if (!brush.begin(2, Tool::Fill) || !brush.commit() || cells != after || !brush.undo() || cells != before || !brush.redo() || cells != after) {
    return 43;
  }

  return 0;
}

int pluginOrder() {
  constexpr auto source = R"(
    class MixedTool : MapTool {
      void end(MapStroke@ stroke) override {
        auto second = stroke.lineCells(1, 0, 1, 0);
        stroke.erase(stroke.lineCells(-1, 0, 0, 0));
        stroke.paint(stroke.lineCells(0, 0, 1, 0), 0, 0);
        stroke.erase(second);
      }
    }

    class RetainedTool : MapTool {
      MapStroke@ previous;

      void begin(MapStroke@ stroke) override {
        @previous = stroke;
        stroke.erase(stroke.lineCells(0, 0, 0, 0));
      }

      void end(MapStroke@ stroke) override {
        stroke.erase(stroke.lineCells(1, 0, 1, 0));
        previous.clearPreview();
      }
    }

    class MixedPlugin : EditorPlugin {
      void onLoad() override {
        editor::addMapTool("mixed", MixedTool());
        editor::addMapTool("retained", RetainedTool());
      }
    }
  )";
  ore::script::PluginUi panel;
  editor::PluginBrush::Tools::Tool tool;
  if (!panel.loadScript(source) || !panel.describeTool("mixed", tool)) {
    return 88;
  }

  Fixture map(2, 1, {A5, 9, 8, 7, 0x9000});
  auto& painter = map.painter;
  editor::PluginBrush brush;
  brush.select(&panel, tool);
  brush.applyTiles = [&](const MapDocument::Stroke& cells, const std::string& label, bool exact) {
    painter.stamp(cells, label, exact);
  };

  const auto stroke = [&](MapDocument& layer, int tile, bool region) {
    using enum glacier::render::InputEventType;
    brush.handle({.type = MouseDown, .button = 1}, 0, layer, tile, region);
    brush.handle({.type = MouseUp, .button = 1}, 1, layer, tile, region);
  };

  painter.setBrush(0);
  stroke(map.layers.front(), 0, false);
  MapDocument regions;
  regions.reset(2, 1, {4, 4});
  stroke(regions, 95, true);
  const auto label = glacier::tr("Paint Tiles");
  if (map.cell(0) != Cell{A5, 9, 0, 0, 0x9000} || map.cell(1) != Cell{A5, 9, 8, 0, 0x9000} || painter.undoText() != label) {
    return 89;
  }

  if (!painter.undo() || painter.isModified() || painter.canUndo() || !painter.redo() || map.cell(0).at(2) != 0 || map.cell(1).at(2) != 8) {
    return 90;
  }

  if (regions.cells() != MapDocument::Layer{95, 0} || regions.undoText() != label) {
    return 91;
  }

  regions.undo();
  if (regions.isModified() || regions.canUndo() || !panel.describeTool("retained", tool)) {
    return 92;
  }

  // A mouse release from the previous document must not write to its replacement.
  using enum glacier::render::InputEventType;
  brush.handle({.type = MouseDown, .button = 1}, 0, regions, 95, true);
  regions.reset(2, 1, {4, 4});
  brush.handle({.type = MouseUp, .button = 1}, 1, regions, 95, true);
  if (regions.isModified() || regions.canUndo() || brush.drawing()) {
    return 94;
  }

  if (!painter.undo()) {
    return 95;
  }

  brush.applyTiles = {};
  brush.bindMap(map.layers, regions);
  brush.bindPainter(painter);
  for (const bool region : {false, true}) {
    auto& active = region ? regions : map.layers.front();
    for (int plane = 0; plane <= ::TilePainter::REGION_LAYER; ++plane) {
      auto& replaced = plane == ::TilePainter::REGION_LAYER ? regions : map.layers.at(plane);
      brush.handle({.type = MouseDown, .button = 1}, 0, active, 95, region);
      replaced.reset(replaced.width, replaced.height, replaced.cells());
      if (brush.drawing()) {
        return 96;
      }

      brush.handle({.type = MouseUp, .button = 1}, 1, active, 95, region);
      if (regions.isModified() || painter.isModified() || regions.canUndo() || painter.canUndo()) {
        return 97;
      }
    }
  }

  painter.reset();
  painter.setBrush(0);
  brush.handle({.type = MouseDown, .button = 1}, 0, map.layers.front(), 0, false);
  painter.setMode(Mode::Layer4);
  brush.handle({.type = MouseUp, .button = 1}, 1, map.layers.front(), 0, false);
  brush.handle({.type = MouseDown, .button = 1}, 0, regions, 95, true);
  brush.handle({.type = MouseUp, .button = 1}, 1, map.layers.front(), 0, false);
  if (painter.isModified() || painter.canUndo() || regions.canUndo()) {
    return 98;
  }

  stroke(map.layers.front(), 95, false);
  if (map.cell(0) != Cell{A5, 9, 8, 95, 0x9000} || map.cell(1) != Cell{A5, 9, 8, 0, 0x9000} || !painter.undo() || painter.isModified()) {
    return 99;
  }

  stroke(regions, 95, true);
  regions.undo();

  // Accessing a handle from an earlier callback aborts the whole stroke.
  brush.select(&panel, tool);
  stroke(regions, 95, true);
  return regions.cells() == MapDocument::Layer{4, 4} && !regions.canUndo() && regions.canRedo() && !brush.drawing() ? 0 : 93;
}

int shadowsAndPlugins() {
  Fixture map(3, 1, {A5, 9, 8, 7, 0x9000});
  auto& painter = map.painter;
  if (!painter.beginShadow(0, 0) || !painter.dragShadow(5, 0) || painter.drag(0) || !painter.commit() || map.layers.at(4).cells() != MapDocument::Layer{0x9003, 0x9003, 0x9003}) {
    return 50;
  }

  if (!painter.beginShadow(1, 1) || !painter.dragShadow(2, 1) || !painter.commit() || map.cell(0).at(4) != 0x900b || map.cell(1).at(4) != 0x9007 || !painter.undo() || !painter.undo() ||
      painter.isModified()) {
    return 51;
  }

  if (!painter.redo() || !painter.beginShadow(1, 0, true) || !painter.commit() || map.cell(0) != Cell{A5, 9, 8, 7, 0x9001} || !painter.undo() || !painter.undo()) {
    return 52;
  }

  painter.setBrush(6);
  if (!painter.stamp({{-1, 2}, {0, 6}, {1, 0}, {2, 8192}, {3, 8}}, "Plugin") || map.cell(0) != Cell{A5, 9, 7, 6, 0x9000} || map.cell(1) != Cell{A5, 9, 8, 0, 0x9000} || map.cell(2).at(3) != 7) {
    return 53;
  }

  if (painter.undoText() != "Plugin" || !painter.undo() || painter.redoText() != "Plugin" || painter.isModified() || painter.canUndo()) {
    return 54;
  }

  painter.setBrush(0);
  if (!painter.stamp({{0, 0}, {1, TilePainter::ERASE}}, "Clear") || map.cell(0) != Cell{A5, 9, 0, 0, 0x9000} || map.cell(1) != Cell{A5, 9, 8, 0, 0x9000}) {
    return 55;
  }

  painter.setMode(Mode::Layer3);
  if (!painter.stamp({{0, A2 + 12}, {2, A1 + 4}}, "Exact", true) || map.cell(0) != Cell{A5, 9, A2 + 12, 0, 0x9000} || map.cell(2) != Cell{A5, 9, A1 + 4, 7, 0x9000}) {
    return 56;
  }

  return 0;
}

int savedState() {
  Fixture map(2, 1);
  auto& painter = map.painter;
  const auto before = map.layers.at(3).revision();
  if (!map.draw(0, 1) || map.layers.at(3).revision() == before || !painter.isModified() || !map.layers.at(3).isModified() || map.layers.at(3).canUndo()) {
    return 60;
  }

  painter.checkpoint();
  if (painter.isModified() || !painter.undo() || !painter.isModified() || !painter.redo() || painter.isModified()) {
    return 61;
  }

  if (!map.draw(1, 2)) {
    return 62;
  }

  // The host may checkpoint MapState directly after a save.
  for (auto& layer : map.layers) {
    layer.checkpoint();
  }

  if (painter.isModified() || !painter.undo() || !painter.isModified() || !painter.redo() || painter.isModified()) {
    return 63;
  }

  map.layers.at(2).applyStroke({{0, 5}}, "External");
  if (!painter.isModified() || painter.canUndo() || painter.undo() || map.cell(0).at(2) != 5 || !map.draw(1, 3)) {
    return 64;
  }

  if (!painter.begin(0, Tool::Eraser)) {
    return 65;
  }

  for (auto& layer : map.layers) {
    layer.reset(1, 1, {42});
  }

  if (painter.editing() || painter.canUndo() || painter.undo() || painter.isModified() || map.cell(0) != Cell{42, 42, 42, 42, 42} || painter.begin(1, Tool::Pencil)) {
    return 66;
  }

  painter.reset();
  painter.setMode(Mode::Layer4);
  for (int i = 0; i < 129; ++i) {
    if (!map.draw(0, 7 + (i % 2))) {
      return 67;
    }
  }

  int count = 0;
  while (painter.undo()) {
    ++count;
  }

  if (count != 128 || map.cell(0).at(3) != 7 || !painter.isModified()) {
    return 68;
  }

  Fixture changed(2, 1, {A5, 0, 1, 2, 0});
  auto& paint = changed.painter;
  paint.setBrush(3);
  if (!paint.begin(0, Tool::Pencil)) {
    return 69;
  }

  changed.layers.at(3).reset(2, 1, {5, 6});
  if (paint.commit() || paint.isModified() || changed.cell(0) != Cell{A5, 0, 1, 5, 0}) {
    return 72;
  }

  return 0;
}

int importedMaps() {
  for (const auto& [width, height] : {std::pair{512, 128}, std::pair{128, 512}}) {
    Fixture map(width, height, {A5, 1, 2, 3, 0x8000});
    const int last = (width * height) - 1;
    auto& painter = map.painter;
    painter.setMode(Mode::Layer4);
    if (!map.draw(last, 42) || map.cell(last) != Cell{A5, 1, 2, 42, 0x8000} || !painter.undo() || painter.isModified()) {
      return 73;
    }

    if (!painter.beginShadow((width * 2) - 1, (height * 2) - 1) || !painter.commit() || map.cell(last).at(4) != 0x8008 || !painter.undo() || painter.isModified()) {
      return 74;
    }
  }

  Fixture oversized(512, 129);
  return oversized.draw(0, 42) ? 75 : 0;
}

int pointerStrokes() {
  using enum glacier::render::InputEventType;
  Fixture map(4, 1, {A5, 1, 2, 3, 0x8000});
  editor::MapPaintInput input(map.layers);
  input.painter.setMode(Mode::Layer4);
  input.painter.setBrush(A2);
  glacier::render::InputEvent event;
  const auto send = [&](glacier::render::InputEventType type, int button, int column) {
    event.type = type;
    event.button = button;
    return input.handle(event, Tool::Pencil, column < 0 ? -1 : column / 2, column, 0, map.layers.back());
  };

  event.shift = true;
  if (!send(MouseDown, 1, 0) || !send(MouseMove, 0, 7) || send(MouseUp, 3, 7) || !input.painter.editing()) {
    return 76;
  }

  send(MouseUp, 1, -1);
  if (input.painter.editing() || map.layers.at(3).cells() != MapDocument::Layer(4, A2) || !input.painter.undo() || input.painter.isModified()) {
    return 77;
  }

  event.shift = false;
  if (!send(MouseDown, 1, 2) || map.cell(1).at(3) == A2) {
    return 78;
  }

  event.leftButtonHeld = false;
  send(MouseMove, 0, 7);
  if (input.painter.editing() || map.cell(3).at(3) != 3 || !input.painter.undo()) {
    return 79;
  }

  event.leftButtonHeld = true;
  input.shadowPen = true;
  if (!send(MouseDown, 1, 0) || !send(MouseUp, 1, 7) || map.layers.back().cells() != MapDocument::Layer(4, 0x8003)) {
    return 80;
  }

  if (!send(MouseDown, 3, 6) || !send(MouseMove, 0, 1) || map.cell(3).at(4) != 0x8002) {
    return 81;
  }

  input.cancel();
  if (map.layers.back().cells() != MapDocument::Layer(4, 0x8003) || !input.painter.undo() || input.painter.isModified()) {
    return 82;
  }

  return 0;
}

int invalidInputs() {
  Fixture map(1, 1);
  auto& painter = map.painter;
  painter.setBrush(-1);
  if (painter.begin(0, Tool::Pencil) || painter.begin(-1, Tool::Eraser) || painter.beginShadow(-1, 0) || painter.beginShadow(2, 1) || painter.beginShadow(1, 2) || painter.stamp({{9, 1}}, "Invalid")) {
    return 70;
  }

  map.layers.at(2).reset(1, 1, {});
  painter.setBrush(1);
  if (painter.sample(0) != -1 || painter.begin(0, Tool::Fill) || painter.beginShadow(0, 0) || painter.stamp({{0, 1}}, "Invalid") || painter.isModified()) {
    return 71;
  }

  return 0;
}

int roofJoins() {
  constexpr std::array modes{Mode::Layer1, Mode::Layer2, Mode::Layer3, Mode::Layer4};
  constexpr Cell original{A5, 2, 3, 4, 0x800a};
  for (std::size_t plane = 0; plane < modes.size(); ++plane) {
    Fixture map(5, 7, original);
    auto& painter = map.painter;
    painter.setMode(modes.at(plane));
    painter.setBrush(A3);
    if (!painter.begin(6, Tool::Rectangle) || !painter.drag(28) || !painter.commit()) {
      return 83;
    }

    painter.checkpoint();
    const auto joined = map.layers.at(plane).cells();
    // Extending the center column separates the entire roof, including the far end.
    if (!map.draw(2, A3)) {
      return 84;
    }

    for (const int row : {2, 3, 4, 5}) {
      for (const int column : {1, 2, 3}) {
        auto expected = original;
        expected.at(plane) = A3 + (row == 5 ? 13 : 5);
        if (map.cell((row * 5) + column) != expected) {
          return 85;
        }
      }
    }

    const auto separated = map.layers.at(plane).cells();
    if (!painter.undo() || painter.isModified() || map.layers.at(plane).cells() != joined || !painter.redo() || map.layers.at(plane).cells() != separated) {
      return 86;
    }

    if (!map.draw(2, original.at(plane)) || map.layers.at(plane).cells() != joined || painter.isModified()) {
      return 87;
    }

    // A floor change above the roof must not erase a hand-painted seam below.
    if (!map.draw(22, A3 + 5, true) || !map.draw(2, A2) || map.cell(22).at(plane) != A3 + 5 || !painter.undo() || !painter.undo() || painter.isModified()) {
      return 90;
    }

    // A two-column rectangle at the bottom changes the joins at the top.
    painter.setBrush(A3);
    if (!painter.begin(31, Tool::Rectangle) || !painter.drag(32) || map.cell(7).at(plane) != A3 + 6 || map.cell(8).at(plane) != A3 + 7 || !painter.cancel() || map.layers.at(plane).cells() != joined ||
        painter.isModified()) {
      return 89;
    }

    // Each mouse move must use the joins left by the preceding move.
    if (!painter.begin(1, Tool::Pencil) || !painter.drag(2) || !painter.drag(3) || map.cell(22).at(plane) != A3 || !painter.commit() || !painter.undo() || map.layers.at(plane).cells() != joined) {
      return 91;
    }

    // Shift-painting an exact shape must leave adjoining columns untouched.
    if (!map.draw(32, A3, true) || map.layers.at(plane).cells().at(27) != joined.at(27) || !painter.undo() || painter.isModified()) {
      return 88;
    }
  }

  return 0;
}

int groundShadows() {
  // Replacing grass with sand must not erase hand-painted shadows on adjacent ground.
  for (const auto tool : {Tool::Pencil, Tool::Rectangle}) {
    Fixture grass(5, 5, {A2, 0, 0, 0, 0x4005});
    auto& pen = grass.painter;
    pen.setBrush(A2 + 48);
    if (!pen.begin(6, tool) || (tool == Tool::Rectangle && !pen.drag(12)) || !pen.commit()) {
      return 17;
    }

    const int last = tool == Tool::Rectangle ? 2 : 1;
    for (int row = 0; row < 5; ++row) {
      for (int column = 0; column < 5; ++column) {
        const bool painted = row >= 1 && row <= last && column >= 1 && column <= last;
        if (grass.cell((row * 5) + column).at(::TilePainter::SHADOW_LAYER) != (painted ? 0x4000 : 0x4005)) {
          return 18;
        }
      }
    }

    if (!pen.undo() || pen.isModified() || !pen.redo() || !pen.isModified()) {
      return 19;
    }
  }

  return 0;
}
} // namespace

int main() {
  for (auto check : {automatic, autotiles, groundShadows, roofJoins, selectedLayers, previews, fills, pluginOrder, shadowsAndPlugins, savedState, importedMaps, pointerStrokes, invalidInputs}) {
    if (const int error = check()) {
      return error;
    }
  }

  return 0;
}
