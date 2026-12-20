#include "Editor/App/EditorTools.hpp"
#include "Editor/App/Settings/SettingsDialog.hpp"
#include "Editor/Database/TilesetEditor.hpp"
#include "Editor/Map/MapTree.hpp"
#include "Editor/Map/MapViewport.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/util/Utilities.hpp"
#include <charconv>
#include <chrono>
#include <iostream>
#include <print>
#include <unordered_map>

#include <array>
#include <cmath>
#include <fstream>

namespace {
using namespace glacier;
using namespace glacier::dock;
using render::InputEvent;
using render::InputEventType;

Theme editorTheme() {
  auto theme = Theme::dark();
  auto& p = theme.palette;
  p.windowBg = Color::fromHex(0x212121);
  p.surface = Color::fromHex(0x333333);
  p.surfaceHover = Color::fromHex(0x484848);
  p.surfaceActive = Color::fromHex(0x47586a);
  p.base = Color::fromHex(0x262626);
  p.border = Color::fromHex(0x555555);
  p.textPrimary = Color::fromHex(0xf4f4f4);
  p.textSecondary = Color::fromHex(0xcfcfcf);
  p.accent = Color::fromHex(0x84caff);
  theme.metrics.cornerRadius = 6;
  theme.setStyleSheet(R"css(
    PushButton:checked {
      background: #345573;
      border: 1px solid #82bcea;
    }
  )css");
  return theme;
}

class MapCanvas final : public Widget, public editor::MapState {
public:
  struct Cell {
    int x, y, id;
  };
  using SheetBatches = std::array<std::vector<Cell>, 9>;
  std::array<std::array<SheetBatches, 4>, 2> batches;
  std::vector<Cell> shadows, tableEdges;
  std::array<int, 4> visibleRange{};
  std::filesystem::path batchedMap;
  double mapMicros{};
  bool grid = true;
  bool prisonMode = true;
  int selected = 0;
  bool events = true;
  using Tool = editor::MapDocument::Tool;
  Tool tool = Tool::Pencil;
  int region = 1;
  editor::MapViewport viewport;
  bool restoreScroll = true;

  void handle(const InputEvent& e, Vec2 pointer) {
    if (viewport.handle(e, pointer))
      return;
    const auto origin = viewport.origin();
    Rect bounds{origin.x, origin.y, float(tiles.tileSize * document.width), float(tiles.tileSize * document.height)};
    using enum InputEventType;
    if (e.type == KeyEscape || e.type == FocusLost) {
      document.cancel();
      return;
    }
    if (e.type != MouseMove && e.type != MouseDown && e.type != MouseUp) {
      return;
    }
    const float tile = bounds.width / document.width;
    const bool inside = tile > 0 && viewport.view().contains({e.x, e.y}) && bounds.contains({e.x, e.y}) && e.x < bounds.right() && e.y < bounds.bottom();
    int index = -1;
    if (inside) {
      const int x = util::clamp(int((e.x - bounds.x) / tile), 0, document.width - 1), y = util::clamp(int((e.y - bounds.y) / tile), 0, document.height - 1);
      index = y * document.width + x;
      if (events && e.type == MouseDown && e.button == 1 && selected >= 0 && selected < int(actors.size())) {
        actors[selected].x = x;
        actors[selected].y = y;
        return;
      }
    }
    if (events) {
      return;
    }
    if (e.type == MouseDown && inside) {
      if (e.button == 1) {
        document.begin(index, tool, static_cast<std::uint8_t>(region));
      }
      if (e.button == 3) {
        region = document.cells()[index];
      }
    } else if (e.type == MouseMove && document.editing()) {
      if (e.leftButtonHeld == false) {
        document.commit();
      } else {
        document.drag(index);
      }
    } else if (e.type == MouseUp && e.button == 1) {
      document.drag(index);
      document.commit();
    }
  }

  void paint(render::Renderer& renderer, const Theme& theme) override {
    viewport.layout(geometry(), tiles.tileSize * document.width, tiles.tileSize * document.height);
    if (restoreScroll) {
      viewport.scrollTo(entry.scrollX, entry.scrollY);
      restoreScroll = false;
    }
    renderer.pushClipRect(viewport.view());
    const auto start = std::chrono::steady_clock::now();
    paintMap(renderer);
    mapMicros = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    renderer.popClipRect();
    viewport.render(renderer, theme);
  }

  void paintMap(render::Renderer& renderer) {
    const auto origin = viewport.origin();
    const auto view = viewport.view();
    const int w = document.width, h = document.height;
    const float tile = tiles.tileSize;
    const Rect map{origin.x, origin.y, w * tile, h * tile};
    using namespace std::chrono;
    const int frame = prisonMode ? 0 : int(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count() / 500 % 12);
    const int firstX = int((view.x - map.x) / tile);
    const int firstY = int((view.y - map.y) / tile);
    const int lastX = util::min(w, int(std::ceil((view.right() - map.x) / tile)));
    const int lastY = util::min(h, int(std::ceil((view.bottom() - map.y) / tile)));
    // Cells within a layer never overlap, so they can share a sheet draw.
    // Shadows, table edges, upper layers and events remain ordering barriers.
    const std::array range{firstX, firstY, lastX, lastY};
    if (range != visibleRange || batchedMap != path) {
      visibleRange = range;
      batchedMap = path;
      for (auto& pass : batches)
        for (auto& layer : pass)
          for (auto& sheet : layer)
            sheet.clear();
      shadows.clear();
      tableEdges.clear();
      for (int y = firstY; y < lastY; ++y) {
        for (int x = firstX; x < lastX; ++x) {
          const int i = y * w + x;
          if (const auto mask = layers[4 * document.count + i]; mask)
            shadows.push_back({x, y, mask});
          if (y > 0 && tiles.isTable(layers[document.count + i - w]))
            tableEdges.push_back({x, y, i});
          for (int layer = 0; layer < 4; ++layer) {
            const int id = layers[layer * document.count + i];
            const int sheet = editor::MapTiles::sheet(id);
            if (sheet >= 0 && sheet < int(tiles.images.size()))
              batches[tiles.isUpper(id)][layer][sheet].push_back({x, y, id});
          }
        }
      }
    }
    const auto bounds = [&](Cell cell) { return Rect{map.x + cell.x * tile, map.y + cell.y * tile, tile, tile}; };
    const auto paintTiles = [&](bool upper) {
      for (int layer = 0; layer < 4; ++layer) {
        if (!upper && layer == 2) {
          for (const auto shadow : shadows) {
            const auto cell = bounds(shadow);
            for (int q = 0; q < 4; ++q)
              if (shadow.id & (1 << q))
                renderer.drawRectFilled({cell.x + q % 2 * tile / 2, cell.y + q / 2 * tile / 2, tile / 2, tile / 2}, Color::fromHex(0, .5f));
          }
          for (const auto edge : tableEdges) {
            const auto i = edge.id;
            tiles.paintTableEdge(renderer, bounds(edge), layers[document.count + i - w], layers[i], layers[document.count + i]);
          }
        }
        for (const auto& sheet : batches[upper][layer])
          for (const auto cell : sheet)
            tiles.paint(renderer, bounds(cell), cell.id, frame);
      }
    };
    paintTiles(false);
    // Prison mode keeps every event accessible above roof tiles while editing.
    if (prisonMode)
      paintTiles(true);
    std::vector<int> order;
    for (int i = 0; i < int(actors.size()); ++i)
      order.push_back(i);
    std::ranges::sort(order, {}, [&](int i) { return actors[i].order(); });
    bool upperDrawn = prisonMode;
    for (int i : order) {
      const auto& actor = actors[i];
      if (!upperDrawn && actor.priority > 1) {
        paintTiles(true);
        upperDrawn = true;
      }
      if (!events)
        continue;
      Rect r{map.x + actor.x * tile, map.y + actor.y * tile, tile, tile};
      if (!util::rectOverlaps(r, view))
        continue;
      renderer.drawRect(r, Color::fromHex(0x173046, .85f), i == selected ? Color::fromHex(0xffc34b) : Color::fromHex(0xffffff), 3, i == selected ? 3 : 1);
      auto label = std::to_string(actor.id);
      renderer.drawText(util::centerTextInRect(r, renderer.measureText(label), 0, 0), label, Color::fromHex(0xffffff));
    }
    if (!upperDrawn)
      paintTiles(true);
    if (!events) {
      constexpr std::array colors{0x8b58cb, 0x1979ca, 0xd46a33, 0x29845b, 0xb43265, 0x46608f};
      for (int i = 0; i < document.count; ++i) {
        const int value = document.cells()[i];
        if (!value) {
          continue;
        }
        Rect box{map.x + i % w * tile, map.y + i / document.width * tile, tile, tile};
        renderer.drawRectFilled(box, Color::fromHex(colors[value % 6], .78f));
        const auto label = std::to_string(value);
        if (renderer.measureText(label).width < tile) {
          renderer.drawText(util::centerTextInRect(box, renderer.measureText(label), 0, 0), label, Color{});
        }
      }
    }
    if (grid) {
      auto line = Color::fromHex(0x243e56, .15f);
      for (int x = 1; x < w; ++x) {
        renderer.drawRectFilled({map.x + x * tile, map.y, 1, map.height}, line);
      }
      for (int y = 1; y < h; ++y) {
        renderer.drawRectFilled({map.x, map.y + y * tile, map.width, 1}, line);
      }
    }
  }
};
} // namespace

int main(int argc, char** argv) {
  Log::installLogHook();
  using namespace glacier;
  using namespace glacier::dock;
  std::filesystem::path source, snapshot, plugin, layout;
  bool design = false, debug = false, profile = false;
  render::RendererConfig config{};
  int page = 0;
  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    if (arg == "--snapshot" && i + 1 < argc)
      snapshot = argv[++i];
    else if (arg == "--plugin" && i + 1 < argc)
      plugin = argv[++i];
    else if (arg == "--layout" && i + 1 < argc)
      layout = argv[++i];
    else if (arg == "--profile")
      profile = true;
    else if (arg == "--gl")
      config.backend = render::BackendType::OpenGL;
    else if (arg == "--vk")
      config.backend = render::BackendType::Vulkan;
    else if (arg == "--design")
      design = true;
    else if (arg == "--debug-windows")
      debug = true;
    else if (arg == "--tileset-view")
      page = 2;
    else if (arg == "--regions")
      page = 1;
    else if (!arg.starts_with("--"))
      source = argv[i];
  }
  if (source.empty()) {
    std::cerr << "Usage: OpenRPGEditor <project directory or game file> [--regions | --tileset-view]\n";
    return 2;
  }
  editor::Project project;
  if (auto result = project.open(source); result.hasErrors()) {
    return 1;
  }
  Application app("OpenRPGEditor", "OpenRPGEditor", "1");
  config.vsync = false;
  config.windowTitle = "OpenRPGEditor — " + project.title;
  config.initialWidth = 1440;
  config.initialHeight = 900;
  render::Renderer renderer(config);
  Theme theme = editorTheme();
  WindowManager windows(renderer.device());
  DockManager docks(&windows);
  DockWidget events("Events"), tilesets("Tilesets"), maps("Maps"), properties("Map Properties");
  TableView eventList, fields;
  ListWidget regions;

  editor::MapTree tree;
  tree.setBranchLines(TreeView::BranchLines::Solid);
  tree.setBranchRadius(6.f);
  MapCanvas canvas;
  if (auto result = canvas.load(project, project.maps.front()); result.hasErrors()) {
    return 1;
  }
  eventList.setHeaders({"Event", "ID"});
  fields.setHeaders({"Property", "Value"});
  auto updateMap = [&] {
    eventList.clearRows();
    for (const auto& actor : canvas.actors)
      eventList.addRow({canvas.source.at("events").at(actor.id).value("name", ""), std::to_string(actor.id)});
    canvas.selected = canvas.actors.empty() ? -1 : 0;
    eventList.setSelectedRow(canvas.selected);
    fields.clearRows();
    fields.addRow({"ID", std::to_string(canvas.entry.id)});
    fields.addRow({"Name", canvas.entry.name});
    fields.addRow({"Tileset", canvas.tileset});
    fields.addRow({"Width", std::to_string(canvas.document.width)});
    fields.addRow({"Height", std::to_string(canvas.document.height)});
  };
  updateMap();
  tree.populate(project);
  tree.setSelectedRow(tree.rowForMap(0));
  editor::TilesetEditor tileEditor;
  const auto database = project.data / "Tilesets.json";
  if (!tileEditor.load(database)) {
    std::cerr << "Could not load Tilesets.json\n";
    return 1;
  }
  for (int i = 0; i < 256; ++i) {
    regions.addItem(i ? "Region " + std::to_string(i) : "Clear region");
  }
  regions.setSelectedRow(1);
  TabWidget tabs;
  tabs.addTab(&canvas, "Map Editor");
  tabs.addTab(&tileEditor, "Database");
  events.setContentWidget(&eventList);
  tilesets.setContentWidget(&regions);
  maps.setContentWidget(&tree);
  properties.setContentWidget(&fields);
  docks.setCentralWidget(&tabs);
  const auto reset = [&] {
    for (auto* dock : {&events, &tilesets, &maps, &properties}) {
      docks.removeDockWidget(dock);
    }
    docks.setLeftRatio(.265f);
    docks.setRightRatio(.2f);
    docks.addDockWidget(&events, DockArea::Left);

    docks.tabifyDockWidget(&events, &tilesets);
    docks.activateDockWidget(&events);
    docks.splitDockWidget(&events, &maps, DockArea::Bottom, .6f);
  };
  reset();
  MenuBar menu;
  ToolBarManager tools;
  auto& fileTools = tools.addToolBar("File");
  auto& editTools = tools.addToolBar("Edit");
  auto& mapTools = tools.addToolBar("Map");
  auto& drawTools = tools.addToolBar("Drawing");
  auto& databaseTools = tools.addToolBar("Database");
  StatusBar status;
  Action openMap("Map Editor"), openDb("Database"), grid("Toggle Grid"), colors("System Colors"), restore("Reset Layout");
  Action eventMode("Events"), regionMode("Regions"), tiles("Tilesets"), pencil("Pencil"), rectangle("Box"), fill("Fill"), erase("Erase"), undo("Undo"), redo("Redo"), save("Save"), load("Reload");
  ActionGroup modes, brushes;
  for (auto* action : {&eventMode, &regionMode, &tiles}) {
    modes.addAction(action);
  }
  for (auto* action : {&pencil, &rectangle, &fill, &erase}) {
    brushes.addAction(action);
  }
  pencil.setChecked(true);
  const auto icons = [&] {
    const auto fa = [&](Action& action, const char* name, unsigned rgb) {
      auto color = Color::fromHex(rgb);
      if (theme.palette.windowBg.r > .5f) {
        color.r *= .52f;
        color.g *= .52f;
        color.b *= .52f;
      }
      action.setIcon(ResourceManager::instance()->loadEditorTexture(std::string("icons/fontawesome/") + name + ".svg", color));
    };
    openMap.setIcon(ResourceManager::instance()->loadEditorTexture("icons/editor/map.svg"));
    eventMode.setIcon(ResourceManager::instance()->loadEditorTexture("icons/editor/events.svg"));
    regionMode.setIcon(ResourceManager::instance()->loadEditorTexture("icons/editor/layers.svg"));
    fa(tiles, "database", 0x86bdfb);
    fa(pencil, "pencil", 0xffcc66);
    fa(rectangle, "square", 0x83b2ea);
    fa(fill, "bucket", 0x62d6cd);
    fa(erase, "eraser", 0xf79aaa);
    fa(undo, "arrow-rotate-left", 0x89bdfb);
    fa(redo, "arrow-rotate-right", 0x89bdfb);
    fa(save, "floppy-disk", 0x80d6a8);
    fa(load, "folder-open", 0xecc26f);
    fa(grid, "table-cells", 0xbfc7d4);
    fa(openDb, "database", 0xa6daba);
  };
  icons();
  auto* file = menu.addMenu("&File");
  file->addAction(&save);
  file->addAction(&load);
  auto* edit = menu.addMenu("&Edit");
  edit->addAction(&undo);
  edit->addAction(&redo);
  auto* mode = menu.addMenu("&Mode");
  for (auto* action : {&openMap, &eventMode, &regionMode, &tiles}) {
    mode->addAction(action);
  }
  auto* draw = menu.addMenu("&Draw");
  for (auto* action : {&pencil, &rectangle, &fill, &erase}) {
    draw->addAction(action);
  }
  auto* view = menu.addMenu("&View");
  Action vsync("Vertical Sync");
  vsync.setCheckable(true);
  view->addAction(&vsync);
  Action previewLayers("Game Layer Preview");
  previewLayers.setCheckable(true);
  view->addAction(&previewLayers);
  previewLayers.triggered.connect([&](bool checked) { canvas.prisonMode = !checked; });
  Action showProperties("Map Properties");
  view->addAction(&showProperties);
  showProperties.triggered.connect([&](bool) {
    if (docks.isDockActive(&properties))
      docks.removeDockWidget(&properties);
    else
      docks.addDockWidget(&properties, DockArea::Right);
  });
  Action guides("Show Tree Lines"), dotted("Dotted Tree Lines");
  Action rounded("Rounded Tree Lines");
  rounded.setCheckable(true);
  rounded.setChecked(true);
  guides.setCheckable(true);
  guides.setChecked(true);
  dotted.setCheckable(true);
  auto updateGuides = [&](bool) {
    using Lines = TreeView::BranchLines;
    tree.setBranchLines(!guides.isChecked() ? Lines::None : dotted.isChecked() ? Lines::Dotted : Lines::Solid);
    dotted.setEnabled(guides.isChecked());
    rounded.setEnabled(guides.isChecked());
    tree.setBranchRadius(rounded.isChecked() ? 6.f : 0.f);
  };
  view->addAction(&grid);
  view->addAction(&guides);
  view->addAction(&dotted);
  view->addAction(&rounded);
  Action borders("System Dock Borders");
  borders.setCheckable(true);
  borders.setChecked(true);
  view->addAction(&borders);
  view->addAction(&colors);
  view->addAction(&restore);
  menu.addMenu("&Tools")->addAction(&openDb);
  editor::EditorTools editorTools(windows, canvas, menu, status);
  if (!editorTools.load(plugin, layout, design))
    status.showMessage("Plugin setup failed. See Debug > Plugin Diagnostics");
  if (debug && !editorTools.openDebuggers())
    return 1;
  for (auto* action : {&load, &save}) {
    fileTools.addAction(action);
  }
  for (auto* action : {&undo, &redo}) {
    editTools.addAction(action);
  }
  for (auto* action : {&openMap, &eventMode, &regionMode, &grid}) {
    mapTools.addAction(action);
  }
  for (auto* action : {&pencil, &rectangle, &fill, &erase}) {
    drawTools.addAction(action);
  }
  databaseTools.addAction(&tiles);
  colors.setCheckable(true);
  auto show = [&](int which) {
    canvas.document.cancel();
    if (which != 2) {
      canvas.events = which == 0;
    }
    tabs.setCurrentIndex(which == 2 ? 1 : 0);
    if (which == 2) {
      tileEditor.showActors(false);
    }
    if (which != 2) {
      docks.activateDockWidget(which == 1 ? &tilesets : &events);
    }
    (which == 2 ? tiles : which == 1 ? regionMode : eventMode).setChecked(true);
    status.showMessage(which == 2 ? "Tilesets   •   Click to cycle flags" : which == 1 ? "Drag to paint, right-click to sample" : "Select an event and click to place it");
  };
  eventMode.triggered.connect([&](bool) { show(0); });
  regionMode.triggered.connect([&](bool) { show(1); });
  tiles.triggered.connect([&](bool) { show(2); });
  regions.rowSelected.connect([&](int index) {
    if (index < 0) {
      return;
    }
    canvas.region = index;
    show(1);
  });
  for (auto* action : {&pencil, &rectangle, &fill, &erase}) {
    action->triggered.connect([&, action](bool) {
      using Tool = MapCanvas::Tool;
      canvas.tool = action == &pencil ? Tool::Pencil : action == &rectangle ? Tool::Rectangle : action == &fill ? Tool::Fill : Tool::Eraser;
      show(1);
    });
  }
  undo.triggered.connect([&](bool) {
    if (tabs.currentIndex() == 1) {
      tileEditor.undo();
    } else {
      canvas.document.undo();
    }
  });
  redo.triggered.connect([&](bool) {
    if (tabs.currentIndex() == 1) {
      tileEditor.undo(true);
    } else {
      canvas.document.redo();
    }
  });
  int mapIndex = 0;
  auto changeMap = [&](int row) {
    editor::MapState next;
    if (auto result = next.load(project, project.maps[row]); !result.hasErrors()) {
      const auto view = canvas.viewport.view();
      const auto origin = canvas.viewport.origin();
      project.maps[mapIndex].scrollX = view.x - origin.x;
      project.maps[mapIndex].scrollY = view.y - origin.y;
      next.entry = project.maps[row];
      static_cast<editor::MapState&>(canvas) = std::move(next);
      canvas.restoreScroll = true;
      canvas.batchedMap.clear();
      mapIndex = row;
      updateMap();
      status.showMessage(canvas.entry.name);
    } else {
      status.showMessage(result.lastError());
      tree.setSelectedRow(tree.rowForMap(mapIndex));
    }
  };
  tree.selectionChanged.connect([&](int visibleRow) {
    const int row = tree.mapIndex(visibleRow);
    if (row < 0 || row == mapIndex)
      return;
    if (canvas.updated() != canvas.source) {
      tree.setSelectedRow(tree.rowForMap(mapIndex));
      status.showMessage("Save or reload the current map before switching");
      return;
    }
    changeMap(row);
  });
  save.triggered.connect([&](bool) {
    if (tabs.currentIndex() == 1) {
      if (!tileEditor.save(database)) {
        status.showMessage("Unable to save Tilesets.json");
        return;
      }
      tileEditor.checkpoint();
      status.showMessage("Saved Tilesets.json");
    } else {
      auto result = canvas.save();
      status.showMessage(!result.hasErrors() ? "Saved " + canvas.path.filename().string() : result.lastError());
    }
  });
  load.triggered.connect([&](bool) {
    if (tabs.currentIndex() == 1)
      status.showMessage(tileEditor.load(database) ? "Reloaded Tilesets.json" : "Reload failed");
    else
      changeMap(mapIndex);
  });
  grid.setCheckable(true);
  grid.setChecked(true);
  auto mapConnection = openMap.triggered.connectScoped([&](bool) { show(canvas.events ? 0 : 1); });
  auto dbConnection = openDb.triggered.connectScoped([&](bool) { show(2); });
  tileEditor.finished.connect([&](bool) { show(canvas.events ? 0 : 1); });
  tileEditor.applied.connect([&] { save.trigger(); });
  auto resetConnection = restore.triggered.connectScoped([&](bool) {
    tools.redock();
    reset();
  });
  using Pref = editor::Preferences;
  editor::SettingsDialog preferences;
  SettingsManager uiSettings("OpenRPGEditor", "OpenRPGEditor", "interface.ini");
  uiSettings.load();
  auto current = Pref::read(uiSettings.settings());
  bool activeSync = false;
  auto applyPreferences = [&](const Pref& prefs) {
    const bool sync = !profile && prefs.checked[Pref::VSync];
    if (sync != activeSync) {
      if (!renderer.window().setVSync(sync)) {
        status.showMessage("The display driver rejected the VSync setting");
        vsync.setChecked(activeSync);
      } else {
        activeSync = sync;
      }
    }
    vsync.setChecked(activeSync);
    current = prefs;
    if (!profile)
      current.checked[Pref::VSync] = activeSync;
    current.applyAlignment();
    const auto& checked = current.checked;
    grid.setChecked(checked[Pref::Grid]);
    canvas.grid = grid.isChecked();
    guides.setChecked(checked[Pref::Guides]);
    dotted.setChecked(checked[Pref::Dotted]);
    rounded.setChecked(checked[Pref::Rounded]);
    updateGuides(false);
    colors.setChecked(checked[Pref::SystemColors]);
    theme = colors.isChecked() ? Theme::system() : checked[Pref::Light] ? Theme::light() : editorTheme();
    if (!checked[Pref::Animations]) {
      theme.metrics.transitionMs = 0;
    }
    theme.metrics.enableDropShadows = checked[Pref::Shadows];
    theme.metrics.autoTextContrast = checked[Pref::Contrast];
    borders.setChecked(checked[Pref::Borders]);
    docks.setFloatingWindowBorders(borders.isChecked());
    if (!checked[Pref::Toolbar]) {
      tools.redock();
    }
    for (auto* bar : tools.toolBars()) {
      bar->setVisible(checked[Pref::Toolbar]);
      bar->setIconOnly(checked[Pref::Icons]);
      bar->setMovable(checked[Pref::Movable]);
    }
    renderer.window().setUserScale(current.scale / 100.f);
    icons();
  };
  auto savePreferences = [&](Pref changed) {
    applyPreferences(changed);
    current.write(uiSettings.settings());
    if (!uiSettings.save()) {
      status.showMessage("Could not save interface settings");
    }
  };
  applyPreferences(current);
  preferences.applied.connect(savePreferences);
  std::array<Action*, 7> toggles{&grid, &guides, &dotted, &rounded, &colors, &borders, &vsync};
  constexpr std::array options{Pref::Grid, Pref::Guides, Pref::Dotted, Pref::Rounded, Pref::SystemColors, Pref::Borders, Pref::VSync};
  for (size_t i = 0; i < toggles.size(); ++i) {
    toggles[i]->triggered.connect([&, i](bool checked) {
      auto changed = current;
      changed.checked[options[i]] = checked;
      savePreferences(changed);
    });
  }
  Action settingsAction("Settings...");
  edit->addAction(&settingsAction);
  settingsAction.triggered.connect([&](bool) { preferences.open(current); });
  if (argc > 1 && std::string_view(argv[1]) == "--settings") {
    preferences.open(current, 1);
  }
  auto eventConnection = eventList.rowSelected.connectScoped([&](int row) {
    canvas.selected = row;
    show(0);
  });
  show(page);
  if (argc > 1 && std::string_view(argv[1]) == "--directions") {
    show(2);
    tileEditor.selectMode(editor::Mode::Direction);
  }
  Vec2 pointer{};
  std::unordered_map<DockWidget*, Vec2> floatingPointers;
  auto content = [&](DockWidget* source, const InputEvent& e) {
    Vec2 pos{e.x, e.y};
    if (source && e.type == InputEventType::MouseMove) {
      floatingPointers[source] = pos;
    }
    auto route = [&](DockWidget& dock, auto& widget) {
      if (source ? source != &dock : (!docks.isDockActive(&dock) || dock.isFloating())) {
        return;
      }
      if (e.type == InputEventType::MouseWheel) {
        if constexpr (requires { widget.handleWheel(e.y, pointer); }) {
          widget.handleWheel(e.y, source ? floatingPointers[source] : pointer);
        }
      }
      if (e.type == InputEventType::MouseMove) {
        widget.handleMouseMove(pos);
      }
      if (e.type == InputEventType::MouseDown && e.button == 1) {
        widget.handleClick(pos);
      }
    };
    route(events, eventList);
    route(tilesets, regions);
    route(maps, tree);
    route(properties, fields);
  };
  using Clock = std::chrono::steady_clock;
  auto periodStart = Clock::now();
  unsigned completed = 0, frames = 0;
  std::string fps = "— FPS";
  std::array<std::vector<double>, 3> samples;
  if (profile)
    for (auto& series : samples)
      series.reserve(1000);
  do {
    const auto frameStart = Clock::now();
    const auto elapsed = std::chrono::duration<double>(frameStart - periodStart).count();
    if (elapsed >= .5 && completed) {
      fps = std::format("{:.0f} FPS", completed / elapsed);
      periodStart = frameStart;
      completed = 0;
    }
    const auto metrics = renderer.window().displayMetrics();
    float w = metrics.logicalViewportWidth(), h = metrics.logicalViewportHeight();
    menu.setGeometry({0, 0, w, 26});
    const Rect viewport{0, 0, w, h};
    preferences.layout(viewport);

    status.setGeometry({0, h - 24, w, 24});
    docks.layout(util::rectInset(tools.layoutIn({0, 26, w, util::max(0.f, h - 50)}), Margins::uniform(theme.metrics.framePaddingY)));
    const bool editingTiles = tabs.currentIndex() == 1;
    undo.setEnabled(editingTiles ? tileEditor.canUndo() : !canvas.events && tabs.currentIndex() == 0 && canvas.document.canUndo());
    redo.setEnabled(editingTiles ? tileEditor.canRedo() : !canvas.events && tabs.currentIndex() == 0 && canvas.document.canRedo());
    status.setSections(
        editingTiles ? std::vector<std::string>{std::string(tileEditor.name()), "Tilesets", fps}
                     : std::vector<std::string>{std::format("{} × {} tiles", canvas.document.width, canvas.document.height), canvas.events ? "Events" : "Region " + std::to_string(canvas.region), fps});
    InputEvent e{};
    while (renderer.window().pollEvent(e)) {
      Vec2 p{e.x, e.y};
      if (preferences.isOpen()) {
        preferences.handle(renderer, e, viewport);
        continue;
      }
      if (menu.handleKey(e)) {
        continue;
      }
      if (menu.openMenuIndex() < 0 && (tools.handleEvent(renderer, e) || docks.handleEvent(e))) {
        continue;
      }
      if (e.type == InputEventType::MouseMove) {
        menu.handleMouseMove(p);
        pointer = p;
      }
      if (e.type == InputEventType::MouseDown && e.button == 1) {
        if (menu.handleClick(p)) {
          continue;
        }
        if (int index = tabs.tabAt(p); index >= 0) {
          show(index == 1 ? 2 : canvas.events ? 0 : 1);
          continue;
        }
      }
      if (tabs.currentIndex() == 1) {
        tileEditor.handle(renderer, e);
      }
      if (tabs.currentIndex() == 0) {
        canvas.handle(e, pointer);
        if (regions.selectedRow() != canvas.region) {
          regions.setSelectedRow(canvas.region);
        }
      }
      content(nullptr, e);
    }
    if (editingTiles) {
      tileEditor.pollPopups();
    }
    if (!preferences.isOpen()) {
      tools.pollFloatingEvents();
      docks.pollFloatingWindowEvents(content);
    }
    renderer.beginFrame(theme);
    menu.render(renderer, theme);
    tools.render(renderer, theme);

    docks.render(renderer, theme);
    status.render(renderer, theme);
    tools.renderPreview(renderer, theme);
    menu.renderOpenPopup(renderer, theme);
    preferences.layout(viewport);
    preferences.render(renderer, theme);
    const auto drawn = Clock::now();
    if (!snapshot.empty() && (!profile || frames == 1060)) {
      renderer.endFrame(false);
      std::vector<uint8_t> pixels;
      uint32_t width, height;
      if (!renderer.window().readPixelsRGBA8(pixels, width, height)) {
        return 1;
      }
      std::ofstream out(snapshot, std::ios::binary);
      out << "P6 " << width << " " << height << " 255\n";
      for (size_t i = 0; i < pixels.size(); i += 4) {
        out.write(reinterpret_cast<char*>(&pixels[i]), 3);
      }
      return out.flush() ? 0 : 1;
    }
    renderer.endFrame();
    if (editingTiles) {
      tileEditor.renderPopups(renderer, theme);
    }
    const auto origin = canvas.viewport.origin();
    const int x = int((pointer.x - origin.x) / canvas.tiles.tileSize);
    const int y = int((pointer.y - origin.y) / canvas.tiles.tileSize);
    const bool onMap = !editingTiles && canvas.viewport.view().contains(pointer) && x >= 0 && x < canvas.document.width && y >= 0 && y < canvas.document.height;
    editorTools.update(renderer, theme, onMap ? y * canvas.document.width + x : -1);
    tools.renderFloating(renderer, theme);
    docks.renderFloatingWindows(renderer, theme);
    ++completed;
    if (profile && ++frames > 60 && frames <= 1060) {
      using Micros = std::chrono::duration<double, std::micro>;
      samples[0].push_back(canvas.mapMicros);
      samples[1].push_back(Micros(drawn - frameStart).count());
      samples[2].push_back(Micros(Clock::now() - frameStart).count());
      if (frames == 1060) {
        constexpr std::array names{"Map CPU", "Frame CPU before submission", "Full frame including presentation"};
        for (size_t i = 0; i < samples.size(); ++i) {
          auto& values = samples[i];
          std::ranges::sort(values);
          std::println("{} in us  median {:.1f}  p95 {:.1f}  worst {:.1f}", names[i], values[500], values[949], values.back());
        }
        std::println("Vertices {}  commands {}  over budget {} / 1000", renderer.drawList().vertices.size(), renderer.drawList().commands.size(), std::ranges::count_if(samples[2], [](double us){ return us > 100; }));
        if (snapshot.empty())
          return 0;
      }
    }
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
      return docks.isDockActive(&events) && maps.geometry().height > events.geometry().height ? 0 : 1;
    }
  } while (GLACIER_WITH_SDL3 && renderer.window().isOpen());
}
