#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Database/Globals.hpp"
#include "Database/Plugins.hpp"
#include "Database/SearchResult.hpp"
#include "Database/TilePainter.hpp"
#include "Editor/App/EditorCommandLine.hpp"
#include "Editor/App/EditorTools.hpp"
#include "Editor/App/EngineRequirements.hpp"
#include "Editor/App/FunctionKeys.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/StartMaps.hpp"
#include "Editor/Database/TileFlags.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Map/EventGraphic.hpp"
#include "Editor/Map/EventMapInput.hpp"
#include "Editor/Map/EventTemplatePlacement.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/MapGrid.hpp"
#include "Editor/Map/MapPaintInput.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/MapWorkspace.hpp"
#include "Editor/Map/Parallax.hpp"
#include "Editor/Map/PluginBrush.hpp"
#include "Editor/Map/PreviewStatePanel.hpp"
#include "Editor/Map/ReferenceSearchDialog.hpp"
#include "Editor/Map/SmallEventMarker.hpp"
#include "Editor/Map/Tilemap/MapPaintCache.hpp"
#include "Editor/Map/Tilemap/MapTiles.hpp"
#include "Editor/Map/Tilemap/TilePainter.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#endif
#include "Editor/App/EditorExit.hpp"
#include "Editor/App/EventWindow.hpp"
#include "Editor/App/FirstBoot/FirstBootWizard.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/Managers/DownloadDialog.hpp"
#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/NWJSPlayTest.hpp"
#include "Editor/App/Managers/NWJSRuntime.hpp"
#include "Editor/App/Managers/NWJSVersionManager.hpp"
#include "Editor/App/NoticeDialog.hpp"
#include "Editor/App/PackageDialog.hpp"
#include "Editor/App/ProjectProgress.hpp"
#include "Editor/App/ProjectRecovery.hpp"
#include "Editor/App/ProjectWorkspace.hpp"
#include "Editor/App/Settings/SettingsDialog.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/App/ToolWindow.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/BattleTest.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Database/RecordNames.hpp"
#include "Editor/Debug/GameDebug.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/EffectPreview.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventDialog.hpp"
#include "Editor/Map/MapBrowser.hpp"
#include "Editor/Map/MapViewport.hpp"
#include "Editor/Map/MapZoom.hpp"
#include "Editor/Map/MapZoomOverlay.hpp"
#include "Editor/Map/PreviewClock.hpp"
#include "Editor/Map/RegionEditor.hpp"
#include "Editor/Map/RegionOverlay.hpp"
#include "Editor/Map/RegionTile.hpp"
#include "Editor/Map/RegionTools.hpp"
#include "Editor/Map/TilePaletteView.hpp"
#include "Editor/Map/TilesetUsage.hpp"
#include "Editor/Project/ErrorCheckingDialog.hpp"
#include "Editor/Project/Git/GitDialog.hpp"
#include "Editor/Project/Import/LcfImport.hpp"
#include "Editor/Project/Import/LcfImportDialog.hpp"
#include "Editor/Project/MigrationDialog.hpp"
#include "Editor/Project/NewProjectDialog.hpp"
#include "Editor/Project/PackageRecovery.hpp"
#include "Editor/Project/PluginPreview.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ProjectFonts.hpp"
#include "Editor/Project/Sound.hpp"
#include "Editor/Project/WebExport.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/dock/DockWidget.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/Toasts.hpp"
#include "glacier/widgets/display/ToolTip.hpp"
#include "Utils/Translation.hpp"
#include <algorithm>
#include <chrono>
#include <format>
#include <iostream>
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace {
using glacier::render::InputEvent;
using glacier::render::InputEventType;

constexpr std::string_view EDITOR_STYLES = R"css(
    PushButton:checked {
      background: #2d4963;
      border: 1px solid #4b7191;
    }
  )css";

glacier::Theme editorTheme() {
  auto theme = glacier::Theme::dark();
  auto& p = theme.palette;
  p.windowBg = glacier::Color::fromHex(0x212121);
  p.surface = glacier::Color::fromHex(0x303234);
  p.surfaceHover = glacier::Color::fromHex(0x3c4045);
  p.surfaceActive = glacier::Color::fromHex(0x394b5e);
  p.base = glacier::Color::fromHex(0x262626);
  p.border = glacier::Color::fromHex(0x44474a);
  p.textPrimary = glacier::Color::fromHex(0xf4f4f4);
  p.textSecondary = glacier::Color::fromHex(0xcfcfcf);
  p.accent = glacier::Color::fromHex(0x68a9df);
  theme.metrics.cornerRadius = 6;
  theme.metrics.headerGradientStrength = .5f;
  theme.setStyleSheet(EDITOR_STYLES);
  return theme;
}

// Docked menus can extend beyond the panel. Floating menus belong to the dock's native frame.
class MapBrowserPanel final : public glacier::Widget {
public:
  MapBrowserPanel(editor::MapBrowser& browser, const glacier::dock::DockWidget& dock)
  : m_browser(browser)
  , m_dock(dock) {}

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    auto& panel = m_browser.widget();
    panel.setGeometry(geometry());
    panel.render(renderer, theme);

    if (m_dock.isFloating() && m_browser.menuOpen()) {
      m_browser.renderOverlay(renderer, theme, geometry());
    }
  }

private:
  editor::MapBrowser& m_browser;
  const glacier::dock::DockWidget& m_dock;
};

class MapCanvas final : public glacier::Widget, public editor::MapState {
public:
  struct Cell {
    int x;
    int y;
    int id;
  };

  using SheetBatches = std::array<std::vector<Cell>, 9>;
  std::array<std::array<SheetBatches, 4>, 2> batches;
  std::vector<Cell> shadows;
  std::vector<Cell> tableEdges;
  std::array<int, 4> visibleRange{};
  editor::MapTileCoverage coverage;
  editor::TileSources tileSources;
  editor::EventPaintOrder eventOrder;
  std::filesystem::path batchedMap;
  editor::RegionOverlay regionOverlay;
  double mapMicros{};
  editor::Parallax parallax;
  editor::MapGrid gridCache;
  editor::SmallEventMarker marker;

  struct PreviewSprite {
    glacier::Rect bounds;
    int row;
  };

  std::vector<PreviewSprite> previewSprites;
  bool grid = true;
  bool prisonMode = true;
  editor::EventMapInput eventInput;
  glacier::Signal<int> eventMoved;
  glacier::Signal<int, const InputEvent&> eventContext;
  glacier::MenuBar eventMenu;
  editor::EventTemplatePlacement eventPlacement;
  bool placementInMap{};

  void revealEvent(int row) {
    if (row < 0 || row >= int(actors.size())) {
      return;
    }

    const auto& actor = actors[row];
    eventInput.cursorCell = (actor.y * document.width) + actor.x;
    if (restoreScroll) {
      return;
    }

    auto view = viewport.view();
    auto origin = viewport.origin();
    const float tile = tileWidth();
    const float x = origin.x + actor.x * tile;
    const float y = origin.y + actor.y * tile;
    if (x < view.x || y < view.y || x + tile > view.right() || y + tile > view.bottom()) {
      viewport.scrollTo((actor.x + .5f) * tile - view.width / 2, (actor.y + .5f) * tile - view.height / 2);
    }
  }

  bool events = true;
  using Tool = editor::MapDocument::Tool;
  Tool tool = Tool::Pencil;
  int layerIndex = 5;
  int brush = 1;

  editor::MapPaintInput painting{layers};
  editor::PluginBrush pluginBrush;

  [[nodiscard]] bool editing() const {
    return painting.painter.editing() || document.editing() || pluginBrush.drawing();
  }

  void cancelStroke() {
    pluginBrush.cancel();
    document.cancel();
    painting.cancel();
    batchedMap.clear();
  }

  void resetPainter() {
    painting.painter.reset();
    painting.painter.setWorld(worldTileset);
    painting.painter.setBrush(layerIndex == 5 ? -1 : brush);
    batchedMap.clear();
  }

  editor::MapViewport viewport;
  bool restoreScroll = true;
  editor::PreviewClock clock;
  editor::MapZoom mapZoom;
  editor::MapZoomOverlay zoomOverlay;

  MapCanvas() {
    pluginBrush.bindMap(layers, document);
    pluginBrush.bindPainter(painting.painter, document, [this] {
      batchedMap.clear();
    });

    zoomOverlay.zoomRequested.connect([this](int step) {
      zoomTo(step);
    });
  }

  [[nodiscard]] glacier::Rect contentsRect() const noexcept override {
    return editor::MapZoomOverlay::viewportRect(geometry());
  }

  [[nodiscard]] bool zoomBlocked() {
    return editing() || eventInput.dragRow >= 0 || viewport.dragging() || regionOverlay.active();
  }

  void layoutZoom() {
    const auto origin = viewport.origin();
    const glacier::Rect map{.x = origin.x, .y = origin.y, .width = tileWidth() * static_cast<float>(document.width), .height = tileWidth() * static_cast<float>(document.height)};
    zoomOverlay.layout(viewport.view(), map, mapZoom, zoomBlocked());
  }

  float zoom() const {
    return mapZoom.scale();
  }

  float tileWidth() const {
    return tiles.tileSize * zoom();
  }

  glacier::Vec2 center() const {
    const auto view = viewport.view();
    const auto origin = viewport.origin();
    return {(view.x - origin.x + view.width / 2) / zoom(), (view.y - origin.y + view.height / 2) / zoom()};
  }

  void zoomTo(int step, std::optional<glacier::Vec2> anchor = {}) {
    if (!anchor) {
      mapZoom.clearWheel();
      painting.shadowX = -1;
      painting.shadowY = -1;
    }

    const float before = zoom();
    mapZoom.setStep(step);
    if (before == zoom()) {
      return;
    }

    if (restoreScroll || document.count == 0 || viewport.view().width <= 0 || viewport.view().height <= 0) {
      restoreScroll = true;
      return;
    }

    viewport.rescale(contentsRect(), tileWidth() * static_cast<float>(document.width), tileWidth() * static_cast<float>(document.height), zoom() / before, anchor);
    const auto point = center();
    entry.scrollX = point.x;
    entry.scrollY = point.y;
  }

  void advancePreview() {
    if (!prisonMode) {
      clock.advance(editor::PreviewClock::Clock::now(), [&] {
        tickPreview();
      });
    }
  }

  void setPreview(bool enabled) {
    regionOverlay.cancel();
    cancelStroke();
    eventInput.dragRow = -1;
    previewSprites.clear();
    prisonMode = !enabled;
    setPreviewPages(enabled);
    clock.reset(editor::PreviewClock::Clock::now());
  }

  void handle(const InputEvent& e, glacier::Vec2 pointer) {
    if (e.type == InputEventType::MouseLeave || e.type == InputEventType::FocusLost) {
      mapZoom.clearWheel();
      painting.shadowX = -1;
      painting.shadowY = -1;
    }

    if (e.type == InputEventType::MouseWheel && e.control && viewport.view().contains(pointer)) {
      if (!zoomBlocked()) {
        zoomTo(mapZoom.wheelTarget(e.y), pointer);
      }

      return;
    }

    if (prisonMode && !events && layerIndex == 5 && regionOverlay.enabled && regionOverlay.handle(e, document, brush, viewport.view(), viewport.origin(), tileWidth())) {
      return;
    }

    if (viewport.handle(e, pointer)) {
      return;
    }

    if (!prisonMode) {
      if (e.type == InputEventType::MouseDown && e.button == 1 && viewport.view().contains(pointer)) {
        eventInput.selected = -1;
        // Hit test the last presented frame from front to back.
        for (const auto& sprite : std::views::reverse(previewSprites)) {
          if (sprite.bounds.contains(pointer)) {
            eventInput.selected = sprite.row;
            break;
          }
        }

        eventInput.eventSelected.emit(eventInput.selected);
      }

      return;
    }

    const auto origin = viewport.origin();
    using enum InputEventType;
    if (e.type == KeyEscape || e.type == FocusLost) {
      cancelStroke();
      eventInput.dragRow = -1;
      eventInput.cursorCell = -1;
      return;
    }

    if (e.type != MouseMove && e.type != MouseDown && e.type != MouseUp) {
      return;
    }

    if (events && eventInput.pressEventTile(e, *this, viewport, tileWidth(), true)) {
      return;
    }

    const float tile = tileWidth();
    const glacier::Rect bounds{.x = origin.x, .y = origin.y, .width = tile * static_cast<float>(document.width), .height = tile * static_cast<float>(document.height)};
    const bool inside = tile > 0 && viewport.view().contains({e.x, e.y}) && bounds.contains({e.x, e.y}) && e.x < bounds.right() && e.y < bounds.bottom();
    int index = -1;
    if (inside) {
      const int column = glacier::util::clamp(static_cast<int>((e.x - bounds.x) / tile), 0, document.width - 1);
      const int row = glacier::util::clamp(static_cast<int>((e.y - bounds.y) / tile), 0, document.height - 1);
      index = (row * document.width) + column;
    }

    if (events) {
      constexpr int secondaryButton = 3;
      if (inside && e.type == MouseDown && e.button == secondaryButton && eventInput.dragRow < 0) {
        eventContext.emit(index, e);
        return;
      }

      if (eventInput.dragRow >= 0) {
        if (e.type == MouseMove && e.leftButtonHeld == false) {
          eventInput.dragRow = -1;
          eventInput.cursorCell = -1;
        } else if (e.type == MouseMove) {
          eventInput.cursorCell = index;
        } else if (e.type == MouseUp && e.button == 1) {
          const int row = std::exchange(eventInput.dragRow, -1);
          eventInput.cursorCell = index;
          if (inside && row < int(actors.size())) {
            const int x = index % document.width;
            const int y = index / document.width;
            if ((x != actors[row].x || y != actors[row].y) && eventAt(x, y) < 0 && moveEvent(row, x, y)) {
              eventMoved.emit(row);
            }
          }
        }
      }

      return;
    }

    const int quarterX = inside ? int(2 * (e.x - bounds.x) / tile) : -1;
    const int quarterY = inside ? int(2 * (e.y - bounds.y) / tile) : -1;
    const bool region = layerIndex == ::TilePainter::skRegionLayer;

    if (!painting.shadowPen && pluginBrush.handle(e, index, region ? document : layers.front(), brush, region, quarterX, quarterY)) {
      return;
    }

    if (!painting.shadowPen && e.type == MouseDown && inside && e.button == 3) {
      brush = region ? document.cells().at(index) : painting.painter.sample(index);
      return;
    }

    if (!region) {
      if (painting.handle(e, tool, index, quarterX, quarterY, layers.back())) {
        batchedMap.clear();
      }

      return;
    }

    editor::MapPaintInput::handleRegion(e, document, tool, index, brush);
  }

  void layoutViewport() {
    viewport.layout(contentsRect(), tileWidth() * static_cast<float>(document.width), tileWidth() * static_cast<float>(document.height));
    if (restoreScroll) {
      const auto view = viewport.view();
      viewport.scrollTo(std::round(entry.scrollX * zoom() - view.width / 2), std::round(entry.scrollY * zoom() - view.height / 2));
      restoreScroll = false;
    }
  }

  [[nodiscard]] std::string modeText() const {
    if (!prisonMode) {
      return glacier::tr("Game Preview");
    }

    if (events) {
      return glacier::tr("Events");
    }

    if (layerIndex == 5) {
      return glacier::trFormat("Region {}", brush);
    }

    if (painting.shadowPen) {
      return glacier::tr("Shadow Pen");
    }

    const auto mode = painting.painter.mode();
    return mode == editor::TilePainter::Mode::Automatic ? glacier::trFormat("Tile {}", brush) : glacier::trFormat("Layer {}  •  Tile {}", static_cast<int>(mode), brush);
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    layoutViewport();
    renderer.pushClipRect(viewport.view());
    const auto start = std::chrono::steady_clock::now();
    paintMap(renderer, theme);
    mapMicros = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    renderer.popClipRect();
    viewport.render(renderer, theme);
    layoutZoom();
    zoomOverlay.render(renderer, theme, geometry());
    eventMenu.renderOpenPopup(renderer, theme);
    if (placementInMap) {
      eventPlacement.render(renderer, theme);
    }
  }

  void paintMap(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    const auto origin = viewport.origin();
    const auto view = viewport.view();
    const int w = document.width;
    const int h = document.height;
    const float tile = tileWidth();
    const glacier::Rect map{origin.x, origin.y, w * tile, h * tile};
    editor::paintCheckerboard(renderer, editor::MapGrid::checkerBounds(map, tile, renderer.pixelSize()), view, tile);
    parallax.paint(renderer, source(), path, map, view, zoom(), !prisonMode, static_cast<std::uint64_t>(clock.frame()));
    const int firstX = int((view.x - map.x) / tile);
    const int firstY = int((view.y - map.y) / tile);
    const int lastX = glacier::util::min(w, int(std::ceil((view.right() - map.x) / tile)));
    const int lastY = glacier::util::min(h, int(std::ceil((view.bottom() - map.y) / tile)));
    // Cells within a layer never overlap, so they can share a sheet draw.
    // Shadows, table edges, upper layers and events remain ordering barriers.
    const std::array range{firstX, firstY, lastX, lastY};
    const bool changed = coverage.update(tiles);
    if (changed) {
      tileSources.clear();
    }

    if (changed || range != visibleRange || batchedMap != path) {
      visibleRange = range;
      batchedMap = path;
      for (auto& pass : batches) {
        for (auto& layer : pass) {
          for (auto& sheet : layer) {
            sheet.clear();
          }
        }
      }

      shadows.clear();
      tableEdges.clear();
      for (int y = firstY; y < lastY; ++y) {
        for (int x = firstX; x < lastX; ++x) {
          const int i = y * w + x;
          if (const auto mask = layers[4].cells()[i]; mask) {
            shadows.push_back({x, y, mask});
          }

          if (y > 0 && tiles.isTable(layers[1].cells()[i - w])) {
            tableEdges.push_back({x, y, i});
          }

          for (int layer = 0; layer < 4; ++layer) {
            const int id = layers[layer].cells()[i];
            const int sheet = coverage.visibleSheet(id);
            if (sheet >= 0 && sheet < int(tiles.images.size())) {
              batches[tiles.isUpper(id)][layer][sheet].push_back({x, y, id});
            }
          }
        }
      }
    }

    const auto bounds = [&](Cell cell) {
      return glacier::Rect{map.x + cell.x * tile, map.y + cell.y * tile, tile, tile};
    };

    const int frame = prisonMode ? 0 : int(clock.frame() / 30 % 12);
    const int focus = prisonMode && !events && layerIndex != 5 && !painting.shadowPen ? static_cast<int>(painting.painter.mode()) - 1 : -1;
    const auto opacity = [focus](int plane) {
      return focus < 0 || focus == plane ? 1.F : .5F;
    };

    const auto paintTiles = [&](bool upper) {
      for (int layer = 0; layer < 4; ++layer) {
        if (!upper && layer == 2) {
          for (const auto shadow : shadows) {
            const auto cell = bounds(shadow);
            for (int q = 0; q < 4; ++q) {
              if (shadow.id & (1 << q)) {
                renderer.drawRectFilled({cell.x + q % 2 * tile / 2, cell.y + q / 2 * tile / 2, tile / 2, tile / 2}, glacier::Color::fromHex(0, .5f));
              }
            }
          }

          for (const auto edge : tableEdges) {
            const auto i = edge.id;
            tiles.paintTableEdge(renderer, bounds(edge), layers.at(1).cells().at(i - w), layers.at(0).cells().at(i), layers.at(1).cells().at(i), opacity(1));
          }
        }

        for (const auto& sheet : batches[upper][layer]) {
          for (const auto cell : sheet) {
            tileSources.paint(renderer, tiles, bounds(cell), cell.id, frame, opacity(layer));
          }
        }
      }
    };

    paintTiles(false);
    // Prison mode keeps every event accessible above roof tiles while editing.
    if (prisonMode) {
      paintTiles(true);
    }

    const auto order = eventOrder.update(actors.size(), [&](std::size_t row) {
      const auto& actor = actors.at(row);
      const float screenY = prisonMode ? static_cast<float>(actor.y) * tile : (motion.at(row).realY * tile) - (static_cast<float>(graphics.at(row).shiftY(tiles)) * zoom());
      return std::tuple{actor.priority, screenY, actor.id == 0, actor.id};
    });

    previewSprites.clear();
    glacier::Rect selection{};
    bool upperDrawn = prisonMode;
    for (int i : order) {
      const auto& actor = actors[i];
      if (!upperDrawn && actor.priority > 1) {
        paintTiles(true);
        upperDrawn = true;
      }

      const float x = prisonMode ? actor.x : motion[i].realX;
      const float y = prisonMode ? actor.y : motion[i].realY;
      glacier::Rect r{map.x + std::round(x * tile), map.y + std::round(y * tile), tile, tile};
      if ((!prisonMode || events) && i == eventInput.selected && glacier::util::rectOverlaps(r, view)) {
        selection = r;
      }

      if (prisonMode && !glacier::util::rectOverlaps(r, view)) {
        continue;
      }

      if (prisonMode) {
        const bool active = events && i == eventInput.selected;
        const float opacity = events ? 1.F : .5F;
        if (tile < 16.F && !active) {
          marker.paint(renderer, r, tiles.tileSize, opacity);
        } else {
          graphics.at(i).paintJailed(renderer, tiles, r, active, opacity);
        }

        continue;
      }

      const auto bounds = graphics.at(i).paintPreview(renderer, tiles, r, frame, i == eventInput.selected);
      if (bounds.width > 0 && glacier::util::rectOverlaps(bounds, view)) {
        previewSprites.push_back({.bounds = bounds, .row = i});
      }
    }

    if (!upperDrawn) {
      paintTiles(true);
    }

    if (prisonMode && events && eventInput.cursorCell >= 0 && (eventInput.dragRow >= 0 || eventInput.selected < 0)) {
      const int column = eventInput.cursorCell % w;
      const int row = eventInput.cursorCell / w;
      const glacier::Rect cell{
          .x = map.x + std::round(static_cast<float>(column) * tile),
          .y = map.y + std::round(static_cast<float>(row) * tile),
          .width = tile,
          .height = tile,
      };
      renderer.drawRectBorder(cell, glacier::Color::fromHex(0), 3.f);
      renderer.drawRectBorder(cell.inset(glacier::Margins::uniform(1)), glacier::Color::fromHex(0xffffff), 1);
    }

    if (prisonMode && !events && layerIndex == 5) {
      regionOverlay.paint(renderer, theme, document, regions, brush, view, origin, tile);
    }

    if (prisonMode && !events) {
      if (painting.shadowPen && painting.shadowX >= 0 && painting.shadowY >= 0) {
        const float half = tile * .5F;
        renderer.drawRectBorder({.x = map.x + (static_cast<float>(painting.shadowX) * half), .y = map.y + (static_cast<float>(painting.shadowY) * half), .width = half, .height = half},
                                theme.palette.accent, 2.F);
      }

      pluginBrush.preview(brush, [&](int x, int y, int value) {
        const auto cell = bounds({x, y, value});
        if (!glacier::util::rectOverlaps(cell, view)) {
          return;
        }

        if (layerIndex == 5) {
          editor::paintRegion(renderer, cell, value);
        } else {
          if (value > 0) {
            tiles.paint(renderer, cell, value, frame);
          }

          auto tint = theme.palette.accent;
          tint.a = .25f;
          renderer.drawRectFilled(cell, tint);
        }

        renderer.drawRectBorder(cell, theme.palette.accent, 1.f);
      });
    }

    if (grid && prisonMode) {
      gridCache.paint(renderer, map, view, tile);
    }

    if (selection.width > 0) {
      editor::EventSelection::paint(renderer, selection);
    }
  }
};
} // namespace

int main(int argc, char** argv) {
  Log::installLogHook();
  using editor::trNoop;
  using glacier::tr;
  using glacier::trFormat;
  editor::EditorCommandLine commandLine;
  if (!commandLine.parse(argc, argv)) {
    std::cerr << commandLine.error << "\nTry OpenRPGEditor --help for usage.\n";
    return 2;
  }

  const auto& args = commandLine.args;
  if (args.has("--help")) {
    std::cout << args.help();
    return 0;
  }

  std::filesystem::path source = args.positional();
  if (args.has("--interactive")) {
    return editor::runDeploymentSession(source, args.value("--web-entry"));
  }

  if (args.has("--export-web")) {
    const auto error = editor::exportWeb(source, args.value("--export-web"), args.value("--web-entry"));
    if (!error.empty()) {
      std::cerr << error << "\n";
      return 1;
    }

    return 0;
  }

  const std::filesystem::path snapshot = args.value("--snapshot");
  const std::filesystem::path plugin = args.value("--plugin");
  const std::filesystem::path layout = args.value("--layout");
  const bool preview = args.has("--game-preview");
  const bool design = args.has("--design");
  const bool designer = args.has("--layout-designer") || (design && plugin.empty());
  const bool pluginEditor = args.has("--plugin-editor");
  const bool gameDebug = args.has("--game-debug");
  const bool debug = args.has("--debug-windows");
  const bool profile = args.has("--profile");
  const bool createAtStartup = args.has("--new-project");
  const bool fileDialog = args.has("--file-dialog");
  const bool smoke = args.has("--smoke");
  const int setupPage = commandLine.setupPage;
  const int animation = commandLine.animation;
  const int animationFrame = commandLine.animationFrame;
  const bool spritePreview = args.has("--effect-sprites");
  int page = args.has("--regions") ? 1 : 0;
  glacier::render::RendererConfig config{};
  if (args.has("--gl")) {
    config.backend = glacier::render::BackendType::OpenGL;
  }

  if (args.has("--vk")) {
    config.backend = glacier::render::BackendType::Vulkan;
  }

  glacier::Application app("OpenRPGEditor", "OpenRPGEditor", "1", {"librpgm"});
  rpgm::i18n::setTranslator(&glacier::tr);
  using Clock = std::chrono::steady_clock;
  constexpr auto translationInterval = std::chrono::milliseconds(500);
  auto nextTranslationCheck = Clock::now() + translationInterval;
  config.vsync = false;
  config.windowTitle = "OpenRPGEditor";
  config.initialWidth = static_cast<std::uint32_t>(commandLine.windowWidth);
  config.initialHeight = static_cast<std::uint32_t>(commandLine.windowHeight);
  nlohmann::ordered_json animationRecord;
  if (animation) {
    if (source.empty()) {
      return 2;
    }

    std::error_code error;
    if (std::filesystem::is_regular_file(source, error)) {
      source = source.parent_path();
    }

    const auto row = rpgm::databaseRecord(source / rpgm::files::projectRelative(rpgm::files::ANIMATIONS), animation);
    if (!row) {
      std::cerr << glacier::trFormat("Could not find animation {}.", animation) << '\n';
      return 2;
    }

    animationRecord = *row;
#if ORE_EFFECT_PREVIEW
    if (!spritePreview && !args.has("--vk") && editor::animationType(animationRecord) == editor::AnimationType::Effekseer) {
      config.backend = glacier::render::BackendType::OpenGL;
    }
#endif
    config.initialWidth = 816;
    config.initialHeight = 624;
  }

  glacier::render::Renderer renderer(config);
  if (!renderer.isValid()) {
    std::cerr << glacier::trFormat("Cannot initialize the editor renderer. {}", renderer.lastError()) << '\n';
    return 1;
  }

  const auto artwork = [](std::string_view svg, std::string_view png) {
    auto& resources = *ResourceManager::instance();
    const auto icon = resources.loadEditorTexture(svg);
    return icon.isNull() ? resources.loadEditorTexture(png) : icon;
  };

  renderer.window().setIcon(artwork("icons/icon.svg", "icons/BaseAppIcon.png"));

  struct AudioLifetime {
    ~AudioLifetime() {
      AudioDevice::shutdown();
    }
  } audioLifetime;

  glacier::Theme theme = editorTheme();
  const bool interactive = snapshot.empty() && !profile && !smoke;
  glacier::SettingsManager uiSettings("OpenRPGEditor", "OpenRPGEditor", "interface.json");
  uiSettings.load();
  if (interactive) {
    const auto file = editor::startup::legacyConfig();
    if (!file.empty() && editor::startup::importLegacy(uiSettings.settings(), file) && !uiSettings.save()) {
      std::cerr << glacier::tr("Could not migrate startup settings.") << '\n';
    }
  }

  editor::configureJsonFormat(uiSettings.settings());
  editor::initializeDeveloperMode(uiSettings.settings(), args.has("--developer-mode"), args.has("--allow-missing-engines"));
  bool allowMissing = editor::allowMissingEngines(uiSettings.settings(), args.has("--allow-missing-engines"));
  editor::Project project;
  auto& fonts = glacier::FontManager::current();
  glacier::DiagnosticBag fontDiagnostics(glacier::spdlogSink(Log::logger(Log::Source::APP)));
  editor::ProjectFonts projectFonts(fonts, fontDiagnostics);
  MapCanvas canvas;
  editor::DatabaseEditor databaseEditor;
  if (!databaseEditor.isEnabled()) {
    std::cerr << databaseEditor.error() << '\n';
    return 1;
  }

  std::filesystem::path database;

  // Project::open changes the resource root. Restore it if the map or database fails validation.
  editor::EventEditors eventEditors;
  bool mzProject = false;
  editor::NewProjectDialog newProject;
  glacier::FileDialog picker;
  auto chooseProject = [&](const std::filesystem::path& directory) {
    glacier::FileDialog::Options options;
    options.title = glacier::tr("Open Project");
    options.directory = directory;
    options.filters = {{glacier::tr("RPG Maker projects"), "*.rpgproject *.rmmzproject"}, {glacier::tr("RPG Maker MV"), "*.rpgproject"}, {glacier::tr("RPG Maker MZ"), "*.rmmzproject"}};
    options.useNative = !fileDialog && snapshot.empty();
    picker.open(std::move(options), &renderer.window());
  };

  const bool chooseAtStartup = source.empty();
  const auto pollTranslations = [&](Clock::time_point now) {
    if (now >= nextTranslationCheck) {
      (void)glacier::translations().poll();
      nextTranslationCheck = now + translationInterval;
    }
  };

  const auto saveFrame = [&] {
    std::vector<uint8_t> pixels;
    uint32_t width;
    uint32_t height;
    if (!renderer.window().readPixelsRGBA8(pixels, width, height)) {
      return 1;
    }

    std::ofstream out(snapshot, std::ios::binary);
    out << "P6 " << width << " " << height << " 255\n";
    for (size_t i = 0; i < pixels.size(); i += 4) {
      out.write(reinterpret_cast<char*>(&pixels[i]), 3);
    }

    return out.flush() ? 0 : 1;
  };

  if (animation) {
    const auto result = editor::previewEffect(renderer, theme, source, animationRecord, snapshot.empty() ? -1 : animationFrame, spritePreview);
    if (!result || snapshot.empty()) {
      return result ? 0 : 1;
    }

    return saveFrame();
  }

  const auto capture = [&] {
    renderer.endFrame(false);
    return saveFrame();
  };

  editor::EditorExit appExit;
  if (setupPage != 0 || (snapshot.empty() && !profile && !smoke && !fileDialog && editor::FirstBootWizard::required(uiSettings.settings(), allowMissing))) {
    editor::FirstBootWizard wizard(uiSettings);
    if (!wizard.open(setupPage != 0 ? setupPage - 1 : 0, allowMissing)) {
      return 1;
    }

    while (wizard.isOpen() && renderer.window().isOpen()) {
      pollTranslations(Clock::now());
      const auto metrics = renderer.window().displayMetrics();
      const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
      wizard.layout(viewport);
      if (!appExit.active()) {
        wizard.poll();
      }

      InputEvent event;
      while (wizard.isOpen() && renderer.window().pollEvent(event)) {
        if (appExit.handle(event, viewport)) {
          if (appExit.confirmed()) {
            return 0;
          }

          continue;
        }

        wizard.handle(renderer, event, viewport);
      }

      if (!wizard.isOpen()) {
        break;
      }

      renderer.beginFrame(theme);
      wizard.render(renderer, theme);
      appExit.render(renderer, theme);
      if (!snapshot.empty()) {
        return capture();
      }

      renderer.endFrame();
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    if (wizard.result() != glacier::DialogCode::Accepted) {
      return 0;
    }

    allowMissing = wizard.allowsMissingEngines();
  }

  const auto hasProject = [&] {
    return !project.maps.empty();
  };

  glacier::dock::WindowManager windows(renderer.device());
  glacier::dock::DockManager docks(&windows);

  editor::MapBrowser mapBrowser(project);
  if (!mapBrowser.ready()) {
    return 1;
  }

  editor::MapWorkspace mapWorkspace(project, canvas, mapBrowser);
  mapWorkspace.stagedCatalogues = [&databaseEditor] {
    return databaseEditor.mapDrafts();
  };
  mapWorkspace.stagedSystem = [&] {
    return databaseEditor.stagedSystem();
  };

  editor::StartMaps starts;
  starts.names = [&project] {
    editor::DatabasePages::Names names;
    for (const auto& entry : project.maps) {
      names.emplace(entry.id, entry.name);
    }

    return names;
  };

  starts.dimensions = [&project, &canvas, &mapWorkspace](int id) -> editor::StartMaps::Size {
    if (project.indexOfMap(id) < 0) {
      return {};
    }

    if (canvas.entry.id == id) {
      return {.width = canvas.document.width, .height = canvas.document.height};
    }

    const auto* map = mapWorkspace.document().map(id);
    if (map == nullptr) {
      return {};
    }

    return {.width = map->at("width").get<int>(), .height = map->at("height").get<int>()};
  };

  databaseEditor.setStartMaps(std::move(starts));

  editor::ReferenceSearchDialog referenceSearch;
  editor::TilesetUsage tilesetUsage(project, canvas, mapWorkspace.document(), [&](std::string_view file, editor::Json& scratch) {
    return databaseEditor.stagedRecords(file, scratch);
  });
  databaseEditor.tilesets().checkTilesetLimit = [&](int limit) {
    return tilesetUsage.check(limit);
  };
  databaseEditor.tilesets().cancelTilesetCheck = [&] {
    tilesetUsage.cancel();
  };

  mapBrowser.canGenerateDungeon = [] {
    return glacier::Resource::exists(std::format(":/assets/plugins/{}/src/main.as", editor::DungeonGenerator::IDENTIFIER));
  };

  auto& tree = mapBrowser.tree();
  tree.setBranchLines(glacier::TreeView::BranchLines::Solid);
  tree.setBranchRadius(6.f);
  const auto location = [](const auto& actor) {
    return std::format("{},{}", actor.x, actor.y);
  };

  const auto propertyNames = [] {
    return std::array{glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Tileset"), glacier::tr("Width"), glacier::tr("Height")};
  };

  glacier::TableView eventList;
  auto updateEvents = [&](int restoreId = 0) {
    canvas.eventInput.dragRow = -1;
    canvas.eventInput.cursorCell = -1;
    eventList.clearRows();
    for (const auto& actor : canvas.actors) {
      eventList.addRow({canvas.eventName(actor), std::format("{:03}", actor.id), location(actor)}, actor.id != 0);
    }

    const int first = !canvas.actors.empty() && canvas.actors.front().id == 0 ? 1 : 0;
    const int restored = canvas.eventRow(restoreId);
    const int fallback = eventList.isRowEnabled(first) ? first : -1;
    canvas.eventInput.selected = restoreId > 0 && restored >= 0 ? restored : fallback;
    eventList.setSelectedRow(canvas.eventInput.selected);
  };

  glacier::TableView fields;
  const auto updateMapFields = [&] {
    fields.clearRows();
    const auto names = propertyNames();
    fields.addRow({names[0], std::to_string(canvas.entry.id)});
    fields.addRow({names[1], canvas.entry.name});
    fields.addRow({names[2], canvas.tileset});
    fields.addRow({names[3], std::to_string(canvas.document.width)});
    fields.addRow({names[4], std::to_string(canvas.document.height)});
  };

  const auto updateMap = [&] {
    updateEvents();
    updateMapFields();
  };

  editor::RegionEditor regionEditor;
  editor::RegionTools regionTools(canvas.regionOverlay);
  if (!regionTools.ready()) {
    return 1;
  }

  editor::TilePaletteView palette(canvas.tiles);
  const auto syncRegions = [&] {
    palette.setRegionTools(project.extensionsEnabled ? &regionTools : nullptr, project.extensionsEnabled ? &canvas.regions : nullptr);
    regionTools.setRegion(canvas.brush, canvas.regions);
  };

  regionEditor.accepted.connect([&] {
    palette.selectRegion(regionEditor.selectedRegion());
  });

  regionEditor.jumpRequested.connect([&](int x, int y) {
    auto view = canvas.viewport.view();
    canvas.viewport.scrollTo((x + .5f) * canvas.tileWidth() - view.width / 2, (y + .5f) * canvas.tileWidth() - view.height / 2);
    canvas.restoreScroll = false;
  });

  palette.picked.connect([&](int layer, int id) {
    canvas.regionOverlay.cancel();
    canvas.cancelStroke();
    if (layer != 5) {
      canvas.painting.painter.setBrush(id);
    }

    canvas.layerIndex = layer;
    canvas.brush = id;
    if (layer == 5) {
      regionTools.setRegion(id, canvas.regions);
    } else {
      regionTools.setPolygon(false);
    }
  });

  glacier::dock::DockWidget mapDock(trNoop("Map Editor"));
  glacier::dock::DockWidget databaseDock(trNoop("Database"));
  const auto documentAreas = static_cast<glacier::dock::DockArea>(int(glacier::dock::DockArea::Center) | int(glacier::dock::DockArea::Floating));
  const auto panelAreas = static_cast<glacier::dock::DockArea>(int(glacier::dock::DockArea::AllAreas) & ~int(glacier::dock::DockArea::Center));
  glacier::dock::DockWidget mapPanel(trNoop("Events"));
  glacier::dock::DockWidget maps(trNoop("Maps"));
  glacier::dock::DockWidget properties(trNoop("Map Properties"));
  for (auto* panel : {&mapPanel, &maps, &properties}) {
    panel->setAllowedAreas(panelAreas);
  }

  for (auto* editor : {&mapDock, &databaseDock}) {
    editor->setAllowedAreas(documentAreas);
    editor->setFloatingBounds({120, 100, 1000, 720});
  }

  mapDock.setObjectName("mapEditor");
  mapDock.setContentMargins(editor::MapZoomOverlay::dockMargins());
  databaseDock.setObjectName("databaseEditor");
  mapPanel.setObjectName("mapPanel");

  mapPanel.setContentWidget(&eventList);
  MapBrowserPanel browserPanel(mapBrowser, maps);
  maps.setContentWidget(&browserPanel);
  properties.setContentWidget(&fields);

  bool databaseActive = false;
  const auto reset = [&] {
    for (auto* dock : {&mapPanel, &maps, &properties, &mapDock, &databaseDock}) {
      docks.removeDockWidget(dock);
    }

    docks.addDockWidget(&mapDock, glacier::dock::DockArea::Center);
    docks.tabifyDockWidget(&mapDock, &databaseDock);
    docks.activateDockWidget(databaseActive ? &databaseDock : &mapDock);
    docks.setLeftRatio(.265f);
    docks.setRightRatio(.2f);
    docks.addDockWidget(&mapPanel, glacier::dock::DockArea::Left);

    docks.splitDockWidget(&mapPanel, &maps, glacier::dock::DockArea::Bottom, .6f);
  };

  reset();
  glacier::ToolBarManager tools;
  auto& fileTools = tools.addToolBar(glacier::tr("File"));
  auto& editTools = tools.addToolBar(glacier::tr("Edit"));
  auto& mapTools = tools.addToolBar(glacier::tr("Map"));
  auto& drawTools = tools.addToolBar(glacier::tr("Drawing"));
  auto& layerTools = tools.addToolBar(glacier::tr("Layer"));
  auto& databaseTools = tools.addToolBar(glacier::tr("Database"));
  auto& pluginTools = tools.addToolBar(glacier::tr("Plugins"));
  pluginTools.setVisible(false);
  glacier::Action eventMode(trNoop("Events"));
  glacier::Action regionMode(trNoop("Map"));
  glacier::Action tiles(trNoop("Tilesets"));
  glacier::Action pencil(trNoop("Pencil"));
  glacier::Action shadow(trNoop("Shadow Pen"));
  glacier::Action automatic(trNoop("Automatic"));
  glacier::Action firstLayer(trNoop("Layer 1"));
  glacier::Action secondLayer(trNoop("Layer 2"));
  glacier::Action thirdLayer(trNoop("Layer 3"));
  glacier::Action fourthLayer(trNoop("Layer 4"));
  const std::array layerActions{&automatic, &firstLayer, &secondLayer, &thirdLayer, &fourthLayer};
  glacier::ActionGroup layerModes;
  for (auto* action : layerActions) {
    layerModes.addAction(action);
    layerTools.addAction(action);
  }

  automatic.setChecked(true);
  glacier::Action polygon(trNoop("Region Polygon"));
  glacier::Action rectangle(trNoop("Box"));
  glacier::Action fill(trNoop("Fill"));
  glacier::Action erase(trNoop("Erase"));
  glacier::ActionGroup modes;
  glacier::ActionGroup brushes;
  for (auto* action : {&eventMode, &regionMode, &tiles}) {
    modes.addAction(action);
  }

  for (auto* action : {&pencil, &rectangle, &fill, &erase, &shadow}) {
    brushes.addAction(action);
  }

  brushes.addAction(&polygon);
  pencil.setChecked(true);
  glacier::Action createProject(trNoop("New Project..."));
  glacier::Action openProject(trNoop("Open Project..."));
#ifdef __APPLE__
  createProject.setShortcut("Cmd+N");
  openProject.setShortcut("Cmd+O");
#else
  createProject.setShortcut("Ctrl+N");
  openProject.setShortcut("Ctrl+O");
#endif
  glacier::Action openMap(trNoop("Map Editor"));
  glacier::Action openDb(trNoop("Database"));
  glacier::Action grid(trNoop("Toggle Grid"));
  glacier::Action undo(trNoop("Undo"));
  glacier::Action redo(trNoop("Redo"));
  renderer.window().deferCloseRequests(true);
  glacier::Action save(trNoop("Save"));
  glacier::Action load(trNoop("Reload"));
  editor::DownloadManager downloads;
  editor::DownloadDialog downloadDialog(downloads);
  editor::NWJSVersionManager runtimeDialog(downloads);
  editor::NWJSPlayTest playTest;
  auto runtimePath = uiSettings.settings().getValue<std::string>("nwjsExecutable");
  editor::LcfImportDialog lcfDialog;
  editor::GitDialog gitDialog;
  editor::ErrorCheckingDialog errors;
  glacier::Action findReferences(trNoop("Find References…"));
  glacier::Action openGit(trNoop("Git Changes and History…"));
  glacier::MenuBar menu;
  auto* file = menu.addMenu(trNoop("&File"));
  file->addAction(&createProject);
  file->addAction(&openProject);
  file->addAction(&save);
  file->addAction(&load);
  auto* edit = menu.addMenu(trNoop("&Edit"));
  edit->addAction(&undo);
  edit->addAction(&redo);
  edit->addAction(&findReferences);
  glacier::Action editEvent(trNoop("Edit Event..."));
  glacier::Action newEvent(trNoop("New Event..."));
  glacier::Action removeEvent(trNoop("Delete Event"));
  for (auto* action : {&editEvent, &newEvent, &removeEvent}) {
    edit->addAction(action);
  }

  auto& placement = canvas.eventPlacement;
  glacier::Action insertTemplate(trNoop("Insert Event Template..."));
  glacier::Action saveTemplate(trNoop("Save as Template..."));
  edit->addAction(&insertTemplate);
  edit->addAction(&saveTemplate);
  auto* templates = canvas.eventMenu.addMenu("");
  templates->addAction(&insertTemplate);
  templates->addAction(&saveTemplate);

  auto* mode = menu.addMenu(trNoop("&Mode"));
  for (auto* action : {&openMap, &eventMode, &regionMode, &tiles}) {
    mode->addAction(action);
  }

  auto* layerMenu = menu.addMenu(trNoop("&Layer"));
  for (auto* action : layerActions) {
    layerMenu->addAction(action);
  }

  auto* draw = menu.addMenu(trNoop("&Draw"));
  for (auto* action : {&pencil, &rectangle, &fill, &erase, &shadow}) {
    draw->addAction(action);
  }

  draw->addAction(&polygon);
  auto* view = menu.addMenu(trNoop("&View"));
  glacier::Action zoomIn(trNoop("Zoom In"));
  glacier::Action zoomOut(trNoop("Zoom Out"));
  glacier::Action actualSize(trNoop("Actual Size"));
  for (auto* action : {&zoomIn, &zoomOut, &actualSize}) {
    view->addAction(action);
  }

  zoomIn.triggered.connect([&](bool) {
    canvas.zoomTo(canvas.mapZoom.step() + 1);
  });

  zoomOut.triggered.connect([&](bool) {
    canvas.zoomTo(canvas.mapZoom.step() - 1);
  });

  actualSize.triggered.connect([&](bool) {
    canvas.zoomTo(editor::MapZoom::ACTUAL);
  });

  glacier::Action vsync(trNoop("Vertical Sync"));
  vsync.setCheckable(true);
  view->addAction(&vsync);
  glacier::Action previewLayers(trNoop("Game Layer Preview"));
  previewLayers.setCheckable(true);
  previewLayers.setChecked(preview);
  canvas.setPreview(preview);
  view->addAction(&previewLayers);
  editor::ToolWindow previewWindow(windows, glacier::tr("Preview Game State"), 480, 560);
  editor::PreviewStatePanel previewPanel(canvas);
  glacier::Action previewState(trNoop("Preview Game State…"));
  view->addAction(&previewState);
  previewState.triggered.connect([&](bool) {
    if (!canvas.prisonMode && hasProject()) {
      previewWindow.open();
    }
  });

  previewLayers.triggered.connect([&](bool checked) {
    canvas.setPreview(checked);
    if (checked && hasProject()) {
      previewWindow.open();
    }
  });

  glacier::Action showProperties(trNoop("Map Properties"));
  view->addAction(&showProperties);
  showProperties.triggered.connect([&](bool) {
    if (docks.isDockActive(&properties)) {
      docks.removeDockWidget(&properties);
    } else {
      docks.addDockWidget(&properties, glacier::dock::DockArea::Right);
    }
  });

  glacier::Action rounded(trNoop("Rounded Tree Lines"));
  rounded.setCheckable(true);
  rounded.setChecked(true);
  glacier::Action guides(trNoop("Show Tree Lines"));
  guides.setCheckable(true);
  guides.setChecked(true);
  glacier::Action dotted(trNoop("Dotted Tree Lines"));
  dotted.setCheckable(true);
  view->addAction(&grid);
  view->addAction(&guides);
  view->addAction(&dotted);
  view->addAction(&rounded);
  glacier::Action borders(trNoop("System Dock Borders"));
  borders.setCheckable(true);
  borders.setChecked(true);
  view->addAction(&borders);
  glacier::Action colors(trNoop("System Colors"));
  view->addAction(&colors);
  glacier::Action restore(trNoop("Reset Layout"));
  view->addAction(&restore);
  auto* toolsMenu = menu.addMenu(trNoop("&Tools"));
  toolsMenu->addAction(&openDb);
  glacier::Action openRuntime(trNoop("NWJS Version Manager…"));
  glacier::Action openDownloads(trNoop("NW.js Downloads…"));
  toolsMenu->addAction(&openRuntime);
  toolsMenu->addAction(&openDownloads);
  glacier::Action importLcf(trNoop("Import RPG Maker 2000/2003 Events…"));
  toolsMenu->addAction(&importLcf);
  glacier::Action checkErrors(trNoop("Error Checking…"));
  toolsMenu->addAction(&checkErrors);
  glacier::Action enableExtensions(trNoop("Enable ORE features for this project…"));
  toolsMenu->addAction(&enableExtensions);
  glacier::Action layoutDesigner(trNoop("Layout Designer…"));
  toolsMenu->addAction(&layoutDesigner);
  glacier::StatusBar status;
  glacier::Toasts toasts;
  glacier::ToolTip toolTips;
  using Toast = glacier::Toasts::Kind;
  const auto notify = [&](Toast kind, std::string message) {
    status.showMessage(message);
    toasts.post(kind, std::move(message));
  };

  auto* game = menu.addMenu(trNoop("&Game"));
  glacier::Action play(trNoop("Play Test…"));
  play.setShortcut(glacier::Key::R, glacier::KeyModifier::Control);
  glacier::Action stopPlay(trNoop("Stop Play Test"));
  game->addAction(&play);
  game->addAction(&stopPlay);

  editor::EditorTools editorTools(windows, canvas, menu, status);
  layoutDesigner.triggered.connect([&](bool) {
    editorTools.openDesigner();
  });
#if ORE_LIVE_LAYOUTS
  Action editForm(trNoop("Edit Running Form…"));
  toolsMenu->addAction(&editForm);
  editor::ObjectPicker formPicker;
  std::vector<std::filesystem::path> forms;
  editForm.triggered.connect([&](bool) {
    forms = editor::LiveLayouts::sources();
    if (forms.empty()) {
      notify(Toast::Error, tr("No editable forms are open"));
      return;
    }

    editor::ObjectPicker::Objects labels;
    for (size_t i = 0; i < forms.size(); ++i) {
      labels.emplace(int(i + 1), forms[i].filename().string());
    }

    formPicker.open(tr("Edit Running Form"), std::move(labels), 1, false);
  });

  formPicker.accepted.connect([&] {
    const int selected = formPicker.selectedId();
    if (selected < 1 || selected > int(forms.size()) || !editorTools.openDesigner({}, true)) {
      return;
    }

    editorTools.designer()->setDocument("[]");
    const auto error = editor::LiveLayouts::edit(editorTools.designer()->editor(), forms[selected - 1], [&](std::string reason) {
      notify(Toast::Error, std::move(reason));
    });

    if (!error.empty()) {
      notify(Toast::Error, error);
    } else {
      editorTools.designer()->markClean();
    }
  });
#endif
  editor::GameDebug debugger(windows);
  debugger.addTo(*editorTools.debugMenu());
#if ORE_GAME_DEBUGGER
  glacier::Action debugOnPlay(trNoop("Open Game Debugger on Play Test"));
  debugOnPlay.setCheckable(true);
  debugOnPlay.setChecked(uiSettings.settings().getValue<bool>("openGameDebuggerOnPlayTest", true));
  game->addAction(&debugOnPlay);
  debugOnPlay.toggled.connect([&](bool enabled) {
    if (interactive && (!uiSettings.settings().setValue("openGameDebuggerOnPlayTest", enabled) || !uiSettings.save())) {
      notify(Toast::Warning, tr("Could not save the game debugger preference."));
    }
  });
#endif
  if (designer && !editorTools.openDesigner(layout)) {
    notify(Toast::Error, glacier::tr("Could not open the layout designer"));
  }

  if (!editorTools.load(plugin, designer ? std::filesystem::path{} : layout, design && !designer)) {
    notify(Toast::Error, glacier::tr("Plugin setup failed. See Debug > Plugin Diagnostics"));
  }

  if (interactive) {
    editorTools.startInstalledPlugins(plugin);
  }

  if (pluginEditor && !editorTools.openPluginEditor()) {
    return 1;
  }

  if (debug && !editorTools.openDebuggers()) {
    return 1;
  }

  for (auto* action : {&createProject, &openProject, &save, &load}) {
    fileTools.addAction(action);
  }

  for (auto* action : {&undo, &redo}) {
    editTools.addAction(action);
  }

  for (auto* action : {&openMap, &eventMode, &regionMode, &grid}) {
    mapTools.addAction(action);
  }

  for (auto* action : {&pencil, &rectangle, &fill, &erase, &shadow}) {
    drawTools.addAction(action);
  }

  databaseTools.addAction(&tiles);
  databaseTools.addAction(&debugger.gameDebuggerAction());
  databaseTools.addAction(&editorTools.pluginDebuggerAction());
  const auto icons = [&] {
    const auto fa = [&](glacier::Action& action, const char* name, unsigned rgb) {
      auto color = glacier::Color::fromHex(rgb);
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
    shadow.setIcon(ResourceManager::instance()->loadEditorTexture("icons/editor/shadow-pen.svg"));
    for (std::size_t index = 0; index < layerActions.size(); ++index) {
      layerActions.at(index)->setIcon(ResourceManager::instance()->loadEditorTexture(std::format("icons/editor/layer-{}.svg", index)));
    }

    fa(pencil, "pencil", 0xffcc66);
    fa(rectangle, "square", 0x83b2ea);
    fa(fill, "bucket", 0x62d6cd);
    fa(erase, "eraser", 0xf79aaa);
    fa(undo, "arrow-rotate-left", 0x89bdfb);
    fa(redo, "arrow-rotate-right", 0x89bdfb);
    fa(save, "floppy-disk", 0x80d6a8);
    createProject.setIcon(ResourceManager::instance()->loadEditorTexture("icons/editor/new-project.svg"));
    fa(openProject, "folder-open", 0xecc26f);
    fa(load, "arrow-rotate-right", 0xbfc7d4);
    fa(grid, "table-cells", 0xbfc7d4);
    fa(openDb, "database", 0xa6daba);
    fa(debugger.gameDebuggerAction(), "bug", 0x83dcb6);
    fa(editorTools.pluginDebuggerAction(), "plug", 0xd4a6ff);
  };

  icons();

  colors.setCheckable(true);
  constexpr int databasePage = 2;
  auto show = [&](int which, bool defaultCategory = true) {
    if (!hasProject()) {
      return;
    }

    canvas.eventInput.dragRow = -1;
    canvas.regionOverlay.cancel();
    canvas.cancelStroke();
    if (which != databasePage) {
      canvas.events = which == 0;
    }

    databaseActive = which == databasePage;
    docks.activateDockWidget(databaseActive ? &databaseDock : &mapDock);
    if (which == databasePage && defaultCategory) {
      databaseEditor.showActors(false);
    }

    if (which != databasePage) {
      mapPanel.setTitle(canvas.events ? glacier::tr("Events") : glacier::tr("Tilesets"));
      if (canvas.events) {
        mapPanel.setContentWidget(&eventList);
      } else {
        mapPanel.setContentWidget(&palette);
      }

      if (auto* window = docks.floatingWindowFor(&mapPanel)) {
        window->setTitle(std::string(mapPanel.title()));
      } else {
        docks.activateDockWidget(&mapPanel);
      }
    }

    if (databaseActive) {
      tiles.setChecked(true);
      status.showMessage(glacier::tr("Database   •   Select a record to edit"));
    } else if (canvas.events) {
      eventMode.setChecked(true);
      status.showMessage(glacier::tr("Double-click to edit or create an event."));
    } else {
      regionMode.setChecked(true);
      status.showMessage(glacier::tr("Drag to paint, right-click to sample"));
    }
  };

  eventMode.triggered.connect([&](bool) {
    show(0);
  });

  regionMode.triggered.connect([&](bool) {
    show(1);
  });

  tiles.triggered.connect([&](bool) {
    show(databasePage);
  });

  for (std::size_t index = 0; index < layerActions.size(); ++index) {
    layerActions.at(index)->triggered.connect([&, index](bool) {
      show(1);
      if (canvas.layerIndex == 5) {
        palette.selectPage(0);
      }

      if (canvas.painting.shadowPen) {
        pencil.trigger();
      }

      canvas.painting.painter.setMode(static_cast<editor::TilePainter::Mode>(index));
    });
  }

  for (auto* action : {&pencil, &rectangle, &fill, &erase, &shadow}) {
    action->triggered.connect([&, action](bool) {
      canvas.pluginBrush.select();
      using Tool = MapCanvas::Tool;
      regionTools.setPolygon(false);
      canvas.painting.shadowPen = action == &shadow;
      if (canvas.painting.shadowPen) {
        if (canvas.layerIndex == 5) {
          palette.selectPage(0);
        }

        show(1);
        status.showMessage(glacier::tr("Drag to add or remove shadows. Right-drag to erase."));
        return;
      }

      canvas.tool = action == &pencil ? Tool::Pencil : action == &rectangle ? Tool::Rectangle : action == &fill ? Tool::Fill : Tool::Eraser;
      show(1);
    });
  }

  regionTools.defineRequested.connect([&] {
    if (!regionEditor.open(canvas, canvas.brush)) {
      notify(Toast::Error, glacier::tr("Unable to open the region definitions for this map."));
    }
  });

  polygon.triggered.connect([&](bool) {
    if (!hasProject() || !project.extensionsEnabled) {
      return;
    }

    canvas.pluginBrush.select();
    canvas.painting.shadowPen = false;
    show(1);
    if (canvas.layerIndex != 5 || canvas.brush == 0) {
      palette.selectRegion(1);
    }

    regionTools.setPolygon(true);
    status.showMessage(glacier::tr("Click corners to draw. Drag pips or islands. Shift-drag a selection. Enter finishes, Esc cancels."));
  });

  regionTools.polygonChanged.connect([&](bool active) {
    (active ? polygon : pencil).trigger();
  });

  palette.picked.connect([&](int layer, int) {
    if ((layer != 5 && polygon.isChecked()) || (layer == 5 && shadow.isChecked())) {
      pencil.trigger();
    }
  });

  const auto regionLayer = [&] {
    return canvas.layerIndex == ::TilePainter::skRegionLayer ? &canvas.document : nullptr;
  };

  const auto localHistory = [&](bool forward) -> editor::MapPaintInput::HistoryAction {
    if (!canvas.prisonMode || canvas.editing()) {
      return {};
    }

    if (canvas.events) {
      return {.enabled = canvas.canUndoEvent(forward), .label = {}};
    }

    return canvas.painting.history(forward, regionLayer());
  };

  const auto treeHistory = [&](bool forward, bool localAvailable) {
    if (databaseActive || (!tree.isFocused() && localAvailable)) {
      return false;
    }

    return forward ? mapWorkspace.canRedo() : mapWorkspace.canUndo();
  };

  const auto restoreMapHistory = [&](bool forward) {
    if (localHistory(forward).enabled) {
      if (canvas.events) {
        updateEvents(canvas.undoEvent(forward));
      } else {
        canvas.regionOverlay.cancel();
        canvas.cancelStroke();
        canvas.painting.restore(forward, regionLayer());
      }
    }
  };

  const auto restoreHistory = [&](bool forward) {
    if (databaseActive) {
      databaseEditor.undo(forward);
    } else if (treeHistory(forward, localHistory(forward).enabled)) {
      if (forward) {
        mapWorkspace.redo();
      } else {
        mapWorkspace.undo();
      }
    } else {
      restoreMapHistory(forward);
    }
  };

  undo.triggered.connect([&](bool) {
    restoreHistory(false);
  });

  redo.triggered.connect([&](bool) {
    restoreHistory(true);
  });

  using Pref = editor::Preferences;
  auto selectedId = [&] {
    const int row = canvas.eventInput.selected;
    return row >= 0 && std::cmp_less(row, canvas.actors.size()) ? canvas.actors.at(row).id : 0;
  };

  auto current = Pref::read(uiSettings.settings());
  const auto commandEditors = editorTools.commandEditors();
  databaseEditor.setPluginEditors(commandEditors);
  auto openEvent = [&](bool create) {
    if (!canvas.prisonMode || !canvas.events || eventEditors.embedded() != nullptr) {
      return;
    }

    const int previousSelection = selectedId();
    const int previousCell = canvas.eventInput.cursorCell;
    const int editingId = create ? canvas.nextEventId() : selectedId();
    if (editingId <= 0) {
      return;
    }

    if (create && (previousCell < 0 || canvas.eventAt(previousCell % canvas.document.width, previousCell / canvas.document.width) >= 0)) {
      notify(Toast::Warning, glacier::tr("Select an empty map tile first."));
      return;
    }

    const bool separate = eventEditors.isOpen();
    auto* session = eventEditors.create(windows, editingId, canvas, mzProject);
    if (session == nullptr) {
      return;
    }

    auto& eventDialog = session->dialog;
    eventDialog.configureExtensions(databaseEditor.eventExtensions(canvas.entry.id));
    eventDialog.setPluginEditors(commandEditors.open, commandEditors.list);

    eventDialog.configurePickers(current.checked.at(Pref::GroupedObjects), mzProject, [&databaseEditor](bool variables, auto& names) {
      return databaseEditor.editNames(variables, names);
    });

    eventDialog.setHideDisabledValues(current.checked[Pref::HideDisabledValues]);
    const bool extensions = project.extensionsEnabled && editor::projectExtensionsEnabled(project.data.parent_path());
    const auto rollbackEvent = [&, editingId, previousSelection, previousCell] {
      if (canvas.finishEventPreview(editingId, false)) {
        eventEditors.refreshEventName(editingId);
        updateEvents(previousSelection);
        if (!previousSelection) {
          canvas.eventInput.selected = -1;
          eventList.setSelectedRow(-1);
        }

        canvas.eventInput.cursorCell = previousCell;
        notify(Toast::Info, glacier::tr("Event changes discarded."));
      }
    };

    const auto commitEvent = [&, editingId, rollbackEvent, session](bool accept) {
      if (canvas.previewEvent(editingId, session->dialog.event())) {
        if (accept) {
          canvas.finishEventPreview(editingId, true);
        }

        eventEditors.refreshEventName(editingId);
        updateEvents(editingId);
        canvas.revealEvent(canvas.eventInput.selected);
        notify(Toast::Success, glacier::tr("Event updated. Save the map to write changes."));
      } else {
        if (accept) {
          rollbackEvent();
        }

        notify(Toast::Error, glacier::tr("Invalid event."));
      }
    };

    eventDialog.applied.connect([commitEvent] {
      commitEvent(false);
    });

    eventDialog.accepted.connect([commitEvent] {
      commitEvent(true);
    });

    eventDialog.rejected.connect(rollbackEvent);
    if (create) {
      eventDialog.open(editor::defaultEvent(editingId, previousCell % canvas.document.width, previousCell / canvas.document.width), canvas.document.width, canvas.document.height, extensions);
    } else {
      eventDialog.open(canvas.eventData(editingId), canvas.document.width, canvas.document.height, extensions);
    }

    eventDialog.setDetached(separate);
  };

  editEvent.triggered.connect([&](bool) {
    openEvent(false);
  });

  newEvent.triggered.connect([&](bool) {
    openEvent(true);
  });

  const auto canUseTemplates = [&] {
    return hasProject() && canvas.events && canvas.prisonMode && project.extensionsEnabled && !eventEditors.isOpen() && !placement.isOpen();
  };

  const auto canPlace = [&](int cell) {
    return canUseTemplates() && cell >= 0 && canvas.document.width > 0 && cell / canvas.document.width < canvas.document.height &&
           canvas.eventAt(cell % canvas.document.width, cell / canvas.document.width) < 0;
  };

  canvas.eventContext.connect([&](int cell, const InputEvent& event) {
    if (!canUseTemplates() || cell < 0 || canvas.document.width <= 0 || cell >= canvas.document.count) {
      return;
    }

    const int row = canvas.eventAt(cell % canvas.document.width, cell / canvas.document.width);
    if (row < 0) {
      canvas.eventInput.selected = -1;
      eventList.setSelectedRow(-1);
    } else if (row != canvas.eventInput.selected) {
      return;
    }

    canvas.eventInput.cursorCell = cell;
    insertTemplate.setEnabled(row < 0);
    saveTemplate.setEnabled(row >= 0);
    editor::CommandMenu::popup(canvas.eventMenu, event, {}, canvas.viewport.view());
  });

  const auto openTemplate = [&](bool save) {
    const int cell = canvas.eventInput.cursorCell;
    if (save ? !canUseTemplates() || selectedId() <= 0 : !canPlace(cell)) {
      return;
    }

    const auto extensions = databaseEditor.eventExtensions(canvas.entry.id);
    if (extensions.templates) {
      const bool grouped = current.checked.at(Pref::GroupedObjects);
      if (save) {
        placement.save(canvas, canvas.eventInput.selected, extensions.templates(), grouped);
      } else {
        placement.open(canvas, cell, extensions.templates(), grouped);
      }

      canvas.placementInMap = placement.isOpen() && docks.hasNativeFloatingWindow(&mapDock) && !mapDock.isMinimized();
      if (canvas.placementInMap) {
        docks.floatingWindowFor(&mapDock)->requestFocus();
      }
    }
  };

  insertTemplate.triggered.connect([&](bool) {
    openTemplate(false);
  });

  saveTemplate.triggered.connect([&](bool) {
    openTemplate(true);
  });

  placement.saved.connect([&] {
    notify(Toast::Success, glacier::tr("Event template saved."));
  });

  placement.failed.connect([&](const std::string& error) {
    notify(Toast::Warning, error);
  });

  placement.inserted.connect([&](int id, const std::vector<std::string>& warnings) {
    updateEvents(id);
    eventList.scrollToRow(canvas.eventInput.selected);
    canvas.revealEvent(canvas.eventInput.selected);
    for (const auto& warning : warnings) {
      notify(Toast::Warning, warning);
    }
  });

  removeEvent.triggered.connect([&](bool) {
    const int id = selectedId();
    if (id > 0 && canvas.editEvent(id, nullptr)) {
      updateEvents();
      notify(Toast::Info, glacier::tr("Event deleted. Undo to restore it."));
    }
  });

  canvas.eventInput.eventSelected.connect([&](int row) {
    eventList.setSelectedRow(row);
    if (row >= 0 && eventEditors.isOpen()) {
      eventList.scrollToRow(row);
      canvas.revealEvent(row);
    }
  });

  canvas.eventInput.editRequested.connect([&] {
    openEvent(selectedId() == 0);
  });

  canvas.eventMoved.connect([&](int row) {
    eventList.setCellText(row, 2, location(canvas.actors[row]));
  });

  glacier::Action editPackage(trNoop("Package Settings..."));
  edit->addAction(&editPackage);
  editor::NoticeDialog notice;
  editor::PackageDialog package;
  const auto showPackage = [&](int page) {
    if (!package.ready()) {
      notice.show(glacier::tr("Package Settings"), glacier::tr("Could not load the settings layout."), glacier::tr("Check the editor resources."));
    } else if (!package.open(project.data.parent_path(), page)) {
      notice.show(glacier::tr("Package Settings"), glacier::tr("Could not open package.json"), glacier::tr(package.error()));
    }
  };

  const auto regeneratePackage = [&](editor::PackageRecovery& recovery, int page) {
    const auto result = recovery.confirm(project.documents.get(), project.title, mzProject);
    if (result == editor::PackageRecovery::Result::ProjectChanged) {
      notice.show(glacier::tr("Package Settings"), glacier::tr("Project settings changed."), glacier::tr("Reopen the project before regenerating."));
    } else if (result == editor::PackageRecovery::Result::WriteFailed) {
      notice.show(glacier::tr("Package Settings"), glacier::tr("Could not regenerate package.json"), glacier::tr(recovery.package().error()));
    } else if (page >= 0) {
      showPackage(page);
    } else {
      notify(Toast::Success, glacier::tr("Regenerated package.json"));
    }
  };

  const auto openPackage = [&](int page) {
    if (!hasProject() || !project.documents) {
      return;
    }

    editor::PackageRecovery recovery(*project.documents);
    if (!recovery.open() && !recovery.package().malformed()) {
      notice.show(glacier::tr("Package Settings"), glacier::tr("Could not read package.json"), glacier::tr(recovery.package().error()));
      return;
    }

    const bool malformed = recovery.package().malformed();
    if (!recovery.package().exists() || malformed) {
      notice.show(glacier::tr("Regenerate package.json?"), malformed ? glacier::tr("The package file contains invalid JSON.") : glacier::tr("This project has no package.json."),
                  malformed ? glacier::tr("Keep the original as package.json.bak and regenerate?") : glacier::tr("Generate one using this project's settings?"),
                  [&, page, request = std::move(recovery)] mutable {
                    regeneratePackage(request, page);
                  });
      return;
    }

    if (page >= 0) {
      showPackage(page);
    }
  };

  editPackage.triggered.connect([&](bool) {
    openPackage(0);
  });

  glacier::Action about(trNoop("About OpenRPGEditor"));
  about.setIcon(artwork("icons/castle.svg", "icons/castle.png"));
  menu.addMenu(trNoop("&Help"))->addAction(&about);
  about.triggered.connect([&](bool) {
    notice.showAbout(about.icon());
  });

  glacier::Menu* gitMenu = nullptr;
  const auto syncGit = [&] {
    const bool available = hasProject() && gitDialog.available();
    if (available && !gitMenu) {
      gitMenu = menu.addMenu(trNoop("&Git"));
      gitMenu->setTitle(glacier::tr(gitMenu->objectName()));
      openGit.setText(glacier::tr(openGit.objectName()));
      gitMenu->addAction(&openGit);
    } else if (!available && gitMenu) {
      menu.closeMenus();
      menu.clearHover();
      menu.takeChild(gitMenu);
      gitMenu = nullptr;
    }

    importLcf.setEnabled(hasProject() && canvas.prisonMode && !canvas.zoomBlocked() && !eventEditors.isOpen() && !gitDialog.writing());
    checkErrors.setEnabled(hasProject() && !canvas.editing() && !gitDialog.writing());
    openGit.setEnabled(available && !canvas.editing() && !gitDialog.writing());
  };

  const auto revealEvent = [&](int id) {
    const int row = canvas.eventRow(id);
    if (row < 0 || id <= 0) {
      return false;
    }

    if (!canvas.prisonMode) {
      previewLayers.setChecked(false);
      canvas.setPreview(false);
    }

    show(0);
    canvas.eventInput.selected = row;
    eventList.setSelectedRow(row);
    eventList.scrollToRow(row);
    if (canvas.restoreScroll) {
      const auto& actor = canvas.actors.at(static_cast<std::size_t>(row));
      canvas.entry.scrollX = (static_cast<float>(actor.x) + .5f) * static_cast<float>(canvas.tiles.tileSize);
      canvas.entry.scrollY = (static_cast<float>(actor.y) + .5f) * static_cast<float>(canvas.tiles.tileSize);
    }

    canvas.revealEvent(row);
    return true;
  };

  const auto navigateReference = [&](const SearchResult& result) {
    using Source = SearchResult::ResultSource;
    if (canvas.editing() || !hasProject()) {
      return false;
    }

    mapBrowser.handle({.type = InputEventType::FocusLost});
    if (result.resultSource() == Source::MapProperty) {
      return !eventEditors.isOpen() && mapWorkspace.showMapReference(result.getMapId(), result.getStep());
    }

    if (result.resultSource() == Source::Event) {
      if (eventEditors.isOpen() && result.getMapId() != canvas.entry.id) {
        return false;
      }

      if ((!eventEditors.isOpen() && !mapWorkspace.select(result.getMapId())) || !revealEvent(result.getEventId())) {
        return false;
      }

      openEvent(false);
      auto* session = eventEditors.find(result.getEventId());
      return session != nullptr && (result.getPage() < 0 || session->dialog.selectReference(result.getPage(), result.getStep()));
    }

    if (!databaseEditor.showReference(result)) {
      return false;
    }

    show(databasePage, false);
    return true;
  };

  referenceSearch.navigate.connect([&](const SearchResult& result) {
    if (!navigateReference(result)) {
      notify(Toast::Warning, tr("Could not select this reference. Search again."));
    }
  });

  findReferences.triggered.connect([&](bool) {
    if (hasProject() && !canvas.editing()) {
      referenceSearch.open();
    }
  });

  const auto syncProjectActions = [&] {
    const bool active = hasProject();
    mapDock.setContentWidget(active ? &canvas : nullptr);
    databaseDock.setContentWidget(active ? &databaseEditor : nullptr);
    editorTools.setProjectAvailable(active);
    findReferences.setEnabled(active);
    enableExtensions.setEnabled(active && !project.extensionsEnabled);
    for (auto* action : layerActions) {
      action->setEnabled(active);
    }

    polygon.setEnabled(active && project.extensionsEnabled);
    regionTools.reset();
    if (polygon.isChecked()) {
      pencil.setChecked(true);
    }

    syncRegions();
    for (auto* action :
         {&save, &load, &openMap, &openDb, &editPackage, &eventMode, &regionMode, &tiles, &grid, &previewLayers, &pencil, &rectangle, &fill, &erase, &shadow, &zoomIn, &zoomOut, &actualSize}) {
      action->setEnabled(active);
    }
  };

  syncProjectActions();
  const auto unsaved = [&] {
    return databaseEditor.isModified() || canvas.editing() || mapWorkspace.isModified();
  };

  const auto canChangeProject = [&](bool creating = false) {
    const auto title = creating ? tr("New Project") : tr("Open Project");
    if (gitDialog.writing()) {
      notice.show(title, glacier::tr("Git is updating this project."), glacier::tr("Wait for the Git operation to finish."));
      return false;
    }

    if (!hasProject()) {
      return true;
    }

    if (unsaved()) {
      notice.show(title, glacier::tr("The current project has unsaved changes."), glacier::tr("Save or reload your changes before opening another project."));
      return false;
    }

    return true;
  };

  createProject.triggered.connect([&](bool) {
    if (canChangeProject(true) && !newProject.open(uiSettings.settings(), nullptr, allowMissing)) {
      notice.show(tr("New Project"), tr("Could not open the New Project dialog."), {});
    }
  });

  openProject.triggered.connect([&](bool) {
    if (canChangeProject()) {
      chooseProject(hasProject() ? project.data.parent_path() : editor::startup::path(uiSettings.settings().value("projectBaseDirectory")));
    }
  });

  importLcf.triggered.connect([&](bool) {
    if (!hasProject() || canvas.zoomBlocked() || eventEditors.isOpen() || gitDialog.writing() || !canvas.prisonMode || lcfDialog.isOpen()) {
      return;
    }

    const auto* mappings = databaseEditor.lcfMappings();
    if (!mappings) {
      notify(Toast::Error, tr("Could not read the project's LCF import mappings."));
      return;
    }

    mapBrowser.handle({.type = InputEventType::FocusLost});
    const auto commit = [&](const editor::LcfImport::Request& request, const editor::LcfImport::Change& change) -> std::string {
      if (request.mode == editor::LcfImport::Mode::Common) {
        if (!databaseEditor.replaceCommonEvent(change.id, change.before, change.after)) {
          return databaseEditor.error().empty() ? tr("Could not replace this common event.") : databaseEditor.error();
        }

        show(databasePage, false);
      } else {
        if (!mapWorkspace.replaceEvents(request.targetMap, change.before, change.after)) {
          return mapWorkspace.error().empty() ? tr("Could not update the map events.") : mapWorkspace.error();
        }

        revealEvent(change.id);
      }

      return {};
    };

    if (!lcfDialog.open({
            .mz = mzProject,
            .mapId = canvas.entry.id,
            .eventId = selectedId(),
            .map = {{"width", canvas.document.width}, {"height", canvas.document.height}, {"events", canvas.updatedEvents()}},
            .mappings = *mappings,
            .commonEvents =
                [&] {
                  return databaseEditor.commonEvents();
                },
            .commit = commit,
        })) {
      notify(Toast::Error, tr("Could not open the LCF import window."));
    }
  });

  checkErrors.triggered.connect([&](bool) {
    if (!hasProject() || !project.documents || gitDialog.writing()) {
      return;
    }

    if (unsaved()) {
      notify(Toast::Warning, tr("Save or reload your changes before checking the project."));
      return;
    }

    std::vector<int> ids;
    ids.reserve(project.maps.size());
    for (const auto& map : project.maps) {
      ids.push_back(map.id);
    }

    std::span<const Plugin> enginePlugins;
    if (project.database && project.database->plugins) {
      enginePlugins = project.database->plugins->plugins;
    }

    errors.check().setProject(project.documents, mzProject, std::move(ids), enginePlugins);
    for (const auto& [pluginName, extension] : editorTools.fileExtensions()) {
      errors.check().addEditorExtension(pluginName, extension);
    }

    errors.check().rescan();
    if (!errors.open()) {
      errors.check().clear();
      notify(Toast::Error, tr("Could not open Error Checking."));
    }
  });

  openGit.triggered.connect([&](bool) {
    if (!gitDialog.open()) {
      notify(Toast::Warning, glacier::tr("The Git repository is no longer available."));
    }
  });

  bool pulling = false;
  bool pulled = false;
  gitDialog.setCanPull([&] {
    if (!hasProject() || unsaved()) {
      return false;
    }

    pulling = true;
    return true;
  });

  gitDialog.pulled.connect([&] {
    pulled = true;
  });

  mapWorkspace.center = [&] {
    return canvas.restoreScroll ? glacier::Vec2{.x = canvas.entry.scrollX, .y = canvas.entry.scrollY} : canvas.center();
  };

  mapWorkspace.strokeActive = [&] {
    return canvas.editing();
  };

  mapWorkspace.beforeMapChange = [&] {
    canvas.regionOverlay.cancel();
    canvas.cancelStroke();
    canvas.eventInput.dragRow = -1;
  };

  mapWorkspace.mapChanged = [&](int, bool replaced) {
    if (!replaced) {
      updateMapFields();
      return;
    }

    canvas.resetPainter();
    canvas.restoreScroll = true;
    canvas.parallax.invalidate();
    canvas.setPreview(previewLayers.isChecked());
    syncRegions();
    updateMap();

    if (databaseActive) {
      show(canvas.events ? 0 : 1);
    }

    status.showMessage(canvas.entry.name);
  };

  mapWorkspace.failed.connect([&](std::string error) {
    if (appExit.saving()) {
      return;
    }

    if (mapWorkspace.isOpen()) {
      notice.show(tr("Maps"), tr("Could not complete the map operation."), error);
    } else {
      notify(Toast::Error, std::move(error));
    }
  });

  mapWorkspace.message.connect([&](std::string message) {
    notify(Toast::Success, std::move(message));
  });

  bool refreshingMarker = false;
  const auto refreshPlayer = [&] {
    const int selected = selectedId();
    if (!canvas.refreshPlayer(project)) {
      return;
    }

    // The player is row zero. Keep the selected event by ID and leave the database visible.
    const int cell = canvas.eventInput.cursorCell;
    refreshingMarker = true;
    updateEvents(selected);
    if (selected == 0) {
      canvas.eventInput.selected = -1;
      eventList.setSelectedRow(-1);
    }

    canvas.eventInput.cursorCell = cell;
    refreshingMarker = false;
  };

  const auto publishedTilesets = [&] {
    return project.documents ? project.documents->find(database) : nullptr;
  };

  const auto refreshMapTiles = [&](const rpgm::DatabaseDocuments::Input& previous) {
    if (!hasProject() || canvas.path.empty() || previous == publishedTilesets()) {
      return true;
    }

    if (!canvas.refreshTileset(project)) {
      notify(Toast::Warning, tr("Unable to refresh the map tileset. The previous preview is still visible."));
      return false;
    }

    canvas.painting.commit();
    canvas.painting.painter.setWorld(canvas.worldTileset);
    canvas.batchedMap.clear();
    palette.refreshSheets();
    updateMapFields();
    return true;
  };

  const auto saveDatabase = [&] {
    const auto previous = publishedTilesets();
    const bool polling = databaseEditor.checkingReferences();
    if (!databaseEditor.save(database)) {
      if (databaseEditor.checkingReferences()) {
        if (!polling) {
          status.showMessage(tr("Checking tileset references… Press Esc to cancel."));
        }
      } else {
        status.clearMessage();
        notice.show(tr("Save Database"), tr("Could not save the database."), databaseEditor.error());
      }

      return;
    }

    refreshPlayer();
    status.clearMessage();
    if (refreshMapTiles(previous)) {
      notify(Toast::Success, tr("Saved database"));
    }
  };

  save.triggered.connect([&](bool) {
    if (databaseActive) {
      saveDatabase();
    } else if (mapWorkspace.save()) {
      notify(Toast::Success, tr("Saved maps"));
    }
  });

  load.triggered.connect([&](bool) {
    if (databaseActive) {
      if (!databaseEditor.canChangeDocument()) {
        return;
      }

      const auto previous = publishedTilesets();
      if (databaseEditor.reload()) {
        if (refreshMapTiles(previous)) {
          notify(Toast::Success, glacier::tr("Reloaded database"));
        }
      } else {
        notify(Toast::Error, databaseEditor.error());
      }
    } else {
      mapWorkspace.reload();
    }
  });

  grid.setCheckable(true);
  grid.setChecked(true);
  auto mapConnection = openMap.triggered.connectScoped([&](bool) {
    show(canvas.events ? 0 : 1);
  });

  auto dbConnection = openDb.triggered.connectScoped([&](bool) {
    show(databasePage);
  });

  databaseEditor.finished.connect([&](bool) {
    show(canvas.events ? 0 : 1);
  });

  databaseEditor.applied.connect([&] {
    save.trigger();
  });

  const auto canPlay = [&] {
    return hasProject() && project.documents && !canvas.editing() && !playTest.running();
  };
  const auto chooseRuntime = [&] {
    return runtimeDialog.open(runtimePath, canPlay());
  };
  openRuntime.triggered.connect([&](bool) {
    if (!chooseRuntime()) {
      notify(Toast::Error, tr("Could not open the NWJS Version Manager."));
    }
  });

  openDownloads.triggered.connect([&](bool) {
    if (!downloadDialog.open()) {
      notify(Toast::Error, tr("Could not open NW.js Downloads."));
    }
  });

  runtimeDialog.selected.connect([&](std::string path) {
    runtimePath = std::move(path);
    if (interactive && (!uiSettings.settings().setValue("nwjsExecutable", runtimePath) || !uiSettings.save())) {
      notify(Toast::Warning, tr("Could not save the NW.js selection. It will be used for this session."));
    }
  });

  // Pin the executable named in the confirmation, even in automatic mode.
  const auto resolveRuntime = [&] {
    auto executable = editor::NWJSRuntime::resolve(runtimePath);
    if (executable.empty()) {
      notice.show(tr("NW.js"), tr("Could not find the NW.js executable."), tr("Choose a runtime in Tools → NWJS Version Manager or configure ORE_NWJS or PATH."));
    }

    return executable;
  };

  const auto requestPlay = [&] {
    if (!canPlay()) {
      return;
    }

    const auto runtime = resolveRuntime();
    if (runtime.empty()) {
      return;
    }

    notice.askToPlayTest(project.displayTitle(), runtime, [&, runtime, documents = project.documents] {
      if (documents != project.documents || !canPlay()) {
        return;
      }

      if (!playTest.launch(project.data.parent_path(), runtime)) {
        notice.show(tr("Play Test"), tr("Could not start the play test."), playTest.error());
        return;
      }

      notify(Toast::Info, tr("Play test started."));
#if ORE_GAME_DEBUGGER
      if (debugOnPlay.isChecked() && !debugger.open(playTest.port())) {
        notify(Toast::Warning, tr("Could not open the game debugger."));
      }
#endif
    });
  };

  runtimeDialog.playRequested.connect(requestPlay);
  play.triggered.connect([&](bool) {
    requestPlay();
  });
  stopPlay.triggered.connect([&](bool) {
    playTest.stop();
    notify(Toast::Info, tr("Play test stopped."));
  });

  editor::BattleTest battleTest;
  databaseEditor.battleTestRequested.connect([&](int troopId) {
    if (!hasProject() || !project.documents) {
      return;
    }

    const auto runtime = resolveRuntime();
    if (runtime.empty()) {
      return;
    }

    notice.askToTestBattle(troopId, runtime, [&, troopId, runtime, documents = project.documents] {
      if (documents != project.documents) {
        return;
      }

      const auto overlay = [&](std::string_view name, nlohmann::ordered_json& value) {
        databaseEditor.overlayBattleData(name, value);
      };
      if (!battleTest.prepare(*documents, troopId, overlay) || !battleTest.launch(runtime)) {
        notice.show(tr("Battle Test"), tr("Could not start the battle test."), battleTest.error());
      } else {
        notify(Toast::Info, tr("Battle test started."));
      }
    });
  });

  auto resetConnection = restore.triggered.connectScoped([&](bool) {
    tools.redock();
    reset();
  });

  if (!fonts.findFont("M+ 1m")) {
    fonts.registerFont({.family = "M+ 1m", .assetPath = ":/assets/fonts/mplus-1m-regular.ttf", .pointSize = 14});
  }

  if (!fonts.findFont("Rounded Mplus 1c")) {
    fonts.registerFont({.family = "Rounded Mplus 1c", .assetPath = ":/assets/fonts/MPLUSRounded1c-Medium.ttf", .pointSize = 14, .weight = glacier::FontWeight::Medium});
  }

  const auto resolveFont = [&](const std::string& family, int size, std::string_view fallback) {
    const bool projectAlias = editor::ProjectFonts::isAlias(family);
    if (!projectAlias && !fonts.findFont(family)) {
      fonts.registerSystemFont(family);
    }

    const auto* face = projectAlias ? nullptr : fonts.findFont(family);
    if (!face) {
      face = fonts.findFont(fallback);
    }

    auto font = face ? *face : fonts.defaultFont();
    font.pointSize = float(glacier::util::clamp(size, 8, 32));
    return font;
  };

  auto updateGuides = [&](bool) {
    using Lines = glacier::TreeView::BranchLines;
    tree.setBranchLines(!guides.isChecked() ? Lines::None : dotted.isChecked() ? Lines::Dotted : Lines::Solid);
    dotted.setEnabled(guides.isChecked());
    rounded.setEnabled(guides.isChecked());
    tree.setBranchRadius(rounded.isChecked() ? 6.f : 0.f);
  };

  bool activeSync = false;
  auto applyPreferences = [&](const Pref& prefs) {
    const bool sync = !profile && prefs.checked[Pref::VSync];
    if (sync != activeSync) {
      if (!renderer.window().setVSync(sync)) {
        notify(Toast::Warning, glacier::tr("The display driver rejected the VSync setting"));
        vsync.setChecked(activeSync);
      } else {
        activeSync = sync;
      }
    }

    vsync.setChecked(activeSync);
    current = prefs;
    mapWorkspace.setGroupedObjects(prefs.checked.at(Pref::GroupedObjects));
    referenceSearch.setGroupedObjects(prefs.checked.at(Pref::GroupedObjects));
    databaseEditor.setGroupedObjects(prefs.checked.at(Pref::GroupedObjects));
    if (!profile) {
      current.checked[Pref::VSync] = activeSync;
    }

    current.applyAlignment();
    projectFonts.setEnabled(args.has("--project-fonts") || current.checked[Pref::ProjectFontFallback]);
    fonts.setDefaultFont(resolveFont(current.uiFont, current.uiFontSize, "Noto Sans"));
    auto commandFont = resolveFont(current.commandFont, current.commandFontSize, "M+ 1m");
    commandFont.hinting = glacier::FontHinting::Slight;
    commandFont.supersample = true;
    editor::CommandView::setDefaultCommandFont(commandFont);
    eventEditors.setCommandFont(commandFont);
    const auto& checked = current.checked;
    grid.setChecked(checked[Pref::Grid]);
    canvas.grid = grid.isChecked();
    guides.setChecked(checked[Pref::Guides]);
    dotted.setChecked(checked[Pref::Dotted]);
    rounded.setChecked(checked[Pref::Rounded]);
    updateGuides(false);
    glacier::translations().setPseudoTranslationEnabled(checked[Pref::PseudoTranslation]);
    colors.setChecked(checked[Pref::SystemColors]);
    theme = colors.isChecked() ? glacier::Theme::system() : checked[Pref::Light] ? glacier::Theme::light() : editorTheme();
    if (std::ifstream file(uiSettings.configDirectory() / "theme.css", std::ios::binary); file) {
      std::string css;
      if (!colors.isChecked() && !checked[Pref::Light]) {
        css = EDITOR_STYLES;
      }

      css.append(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
      if (file.bad() || !theme.setStyleSheet(css)) {
        std::cerr << glacier::tr("Could not apply theme.css. Using the built-in theme.") << '\n';
      }
    }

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
      bar->setButtonSize(current.buttonSize);
      bar->setMovable(checked[Pref::Movable]);
    }

    renderer.window().setUserScale(current.scale / 100.f);
    icons();
  };

  applyPreferences(current);
  const auto restoreWorkspace = [&](const std::filesystem::path& root) {
    if (!interactive) {
      return;
    }

    const auto settings = editor::loadWorkspace(root, uiSettings.settings());
    reset();
    if (settings.value("dock.visible.Map Properties") == "1") {
      docks.addDockWidget(&properties, glacier::dock::DockArea::Right);
    }

    if (settings.value("workspace") == "1") {
      docks.restoreLayout(settings);
    }

    canvas.zoomTo(editor::workspaceZoomStep(settings));
    if (!args.has("--regions") && !args.has("--event") && commandLine.category < 0 && !preview) {
      canvas.events = settings.value("mapMode") != "tiles";
      page = settings.value("editorPage") == "database" ? 2 : canvas.events ? 0 : 1;
    }
  };

  const auto saveWorkspace = [&] {
    if (!interactive) {
      return;
    }

    glacier::Settings settings;
    settings.setValue("zoomPercent", std::to_string(canvas.mapZoom.percent()));
    settings.setValue("editorPage", databaseActive ? "database" : "map");
    settings.setValue("mapMode", canvas.events ? "events" : "tiles");
    settings.setValue("dock.visible.Map Properties", "0");
    docks.saveLayout(settings);
    if (!editor::saveWorkspace(project.data.parent_path(), uiSettings.settings(), settings) || (uiSettings.settings().isDirty() && !uiSettings.save())) {
      std::cerr << glacier::tr("Could not save workspace") << '\n';
      notify(Toast::Warning, glacier::tr("Could not save workspace"));
    }
  };

  restoreWorkspace({});
  editor::SettingsDialog preferences;
  auto savePreferences = [&](Pref changed) {
    applyPreferences(changed);
    if (changed.checked[Pref::VSync] != current.checked[Pref::VSync]) {
      preferences.setAppliedVSync(current.checked[Pref::VSync]);
    }

    current.write(uiSettings.settings());
    if (!uiSettings.save()) {
      notify(Toast::Error, glacier::tr("Could not save interface settings"));
    }
  };

  preferences.applied.connect(savePreferences);
  std::array<glacier::Action*, 7> toggles{&grid, &guides, &dotted, &rounded, &colors, &borders, &vsync};
  constexpr std::array options{Pref::Grid, Pref::Guides, Pref::Dotted, Pref::Rounded, Pref::SystemColors, Pref::Borders, Pref::VSync};
  for (size_t i = 0; i < toggles.size(); ++i) {
    toggles[i]->triggered.connect([&, i](bool checked) {
      auto changed = current;
      changed.checked[options[i]] = checked;
      savePreferences(changed);
    });
  }

  glacier::Action settingsAction(trNoop("Settings..."));
  edit->addAction(&settingsAction);

  editor::FunctionKeys functionKeys;
  functionKeys.bind(glacier::Key::F4, findReferences);
  functionKeys.bind(glacier::Key::F5, regionMode);
  functionKeys.bind(glacier::Key::F6, eventMode);
  functionKeys.bind(glacier::Key::F7, previewLayers);
  functionKeys.bind(glacier::Key::F8, settingsAction);
  functionKeys.bind(glacier::Key::F9, openDb);
  functionKeys.bind(glacier::Key::F10, editorTools.pluginManagerAction());
  functionKeys.bind(glacier::Key::F11, openRuntime);
  const auto dispatchFunctionKey = [&](const InputEvent& event) {
    auto* action = functionKeys.find(event);
    if (action == nullptr || databaseEditor.editingOverlay() || canvas.editing() || mapBrowser.menuOpen()) {
      return false;
    }

    menu.closeMenus();
    action->trigger();
    return true;
  };

  std::optional<std::pair<bool, bool>> titleState;
  const auto refreshTitles = [&] {
    if (!hasProject()) {
      return;
    }

    const bool mapChanged = mapWorkspace.isModified();
    const bool databaseChanged = databaseEditor.isModified();
    const auto state = std::pair{mapChanged, databaseChanged};
    if (titleState == state) {
      return;
    }

    titleState = state;
    const auto updateDock = [&](glacier::dock::DockWidget& dock, std::string title, bool modified) {
      if (modified) {
        title += " *";
      }

      dock.setTitle(std::move(title));
      if (auto* window = docks.floatingWindowFor(&dock)) {
        window->setTitle(std::string(dock.title()));
      }
    };

    updateDock(mapDock, glacier::tr("Map Editor"), mapChanged);
    updateDock(databaseDock, glacier::tr("Database"), databaseChanged);
    renderer.window().setTitle(glacier::trFormat("OpenRPGEditor - [{}]", project.displayTitle() + (mapChanged || databaseChanged ? "*" : "")));
  };

  // Menu and action object names retain their source text across catalog
  // changes. Toolbars share the actions and pick up the new labels too.
  const auto retranslate = [&] {
    createProject.setToolTip(glacier::tr("Create a project") + " (" + std::string(createProject.shortcut()) + ")");
    openProject.setToolTip(glacier::tr("Open a project") + " (" + std::string(openProject.shortcut()) + ")");
    save.setToolTip(glacier::tr("Save the active map or database"));
    load.setToolTip(glacier::tr("Reload the active map or database from disk"));
    undo.setToolTip(glacier::tr("Undo the last edit"));
    redo.setToolTip(glacier::tr("Redo the last undone edit"));
    openMap.setToolTip(glacier::tr("Show the map editor"));
    eventMode.setToolTip(glacier::tr("Edit events on the map"));
    regionMode.setToolTip(glacier::tr("Edit map tiles"));
    grid.setToolTip(glacier::tr("Show or hide the tile grid"));
    pencil.setToolTip(glacier::tr("Draw with the selected tile. Hold Shift to preserve its exact shape."));
    shadow.setToolTip(glacier::tr("Draw quarter-tile shadows. Right-drag to erase."));
    automatic.setToolTip(glacier::tr("Choose tile layers automatically"));
    for (std::size_t index = 1; index < layerActions.size(); ++index) {
      layerActions.at(index)->setToolTip(glacier::trFormat("Paint only Layer {}", index));
    }

    rectangle.setToolTip(glacier::tr("Drag to draw a rectangle"));
    fill.setToolTip(glacier::tr("Fill a connected area"));
    erase.setToolTip(glacier::tr("Erase tiles"));
    tiles.setToolTip(glacier::tr("Edit tilesets in the database"));
    debugger.gameDebuggerAction().setToolTip(glacier::tr("Open the game debugger"));
    editorTools.pluginDebuggerAction().setToolTip(glacier::tr("Open plugin diagnostics"));
    for (auto* entry : menu.menus()) {
      entry->setTitle(glacier::tr(entry->objectName()));
      for (auto* action : entry->actions()) {
        action->setText(glacier::tr(action->objectName()));
      }
    }

    mapPanel.setTitle(canvas.events ? glacier::tr("Events") : glacier::tr("Tilesets"));
    maps.setTitle(glacier::tr("Maps"));
    properties.setTitle(glacier::tr("Map Properties"));
    titleState.reset();
    refreshTitles();
    for (auto* dock : {&mapPanel, &maps, &properties}) {
      if (auto* window = docks.floatingWindowFor(dock)) {
        window->setTitle(std::string(dock->title()));
      }
    }

    eventList.setHeaders({glacier::tr("Name"), glacier::tr("ID"), glacier::tr("Location (X,Y)")});
    fields.setHeaders({glacier::tr("Property"), glacier::tr("Value")});
    const auto names = propertyNames();
    for (int row = 0; row < fields.rowCount() && row < int(names.size()); ++row) {
      fields.setCellText(row, 0, names[row]);
    }
  };

  retranslate();
  eventList.setColumnsResizable(true);
  eventList.setColumnWidth(1, 52);
  eventList.setColumnWidth(2, 116);
  eventList.setColumnAlignment(1, glacier::Alignment::Trailing);
  eventList.setColumnAlignment(2, glacier::Alignment::Center);
  fields.setColumnsResizable(true);
  auto translationChange = glacier::translations().changed.connectScoped(retranslate);
  settingsAction.triggered.connect([&](bool) {
    preferences.open(current);
  });

  const auto layoutMain = [&](float w, float h) {
    menu.setGeometry({0, 0, w, 26});
    status.setGeometry({0, h - 24, w, 24});
    const float toolTop = menu.geometry().bottom() + theme.metrics.framePaddingY;
    const glacier::Rect workspace{0, toolTop, w, glacier::util::max(0.f, status.geometry().y - toolTop)};
    docks.layout(glacier::util::rectInset(tools.layoutIn(workspace), glacier::Margins::uniform(theme.metrics.framePaddingY)));
  };

  const auto paintMain = [&] {
    menu.render(renderer, theme);
    tools.render(renderer, theme);

    docks.render(renderer, theme);
    status.render(renderer, theme);
  };

  bool projectOpened = false;
  const auto loadProject = [&](const std::filesystem::path& path) -> std::string {
    projectOpened = false;
    if (snapshot.empty() && !smoke && !profile && !editor::offerProjectRecovery(renderer, theme, path, &appExit)) {
      return appExit.confirmed() ? std::string{} : glacier::tr("Recovery did not finish. Reopen the project to try again.");
    }

    editor::ProjectProgress progress(
        renderer, theme, interactive,
        [&] {
          const auto metrics = renderer.window().displayMetrics();
          layoutMain(metrics.logicalViewportWidth(), metrics.logicalViewportHeight());
          paintMain();
        },
        &appExit);

    progress.show(0, glacier::tr("Loading project…"));
    nlohmann::ordered_json eventsIndex;
    std::jthread references([&] {
      std::error_code ec;
      const auto root = std::filesystem::is_regular_file(path, ec) ? path.parent_path() : path;
      eventsIndex = editor::readRecordNames(root / rpgm::files::projectRelative(rpgm::files::COMMON_EVENTS));
    });

    editor::Project next;
    glacier::DiagnosticBag diagnostics;
    if (!progress.readProject([&] {
          diagnostics = next.read(path);
          references.join();
        })) {
      return {};
    }

    if (diagnostics.hasErrors()) {
      return diagnostics.lastError();
    }

    // Reject invalid hierarchies before detaching the active project or changing its resources.
    {
      editor::MapTreeDocument candidate;
      if (!candidate.open(next)) {
        return candidate.error();
      }
    }

    ResourceManager::instance()->setBasepath(next.data.parent_path().string());
    progress.show(10, glacier::tr("Loading the first map…"));
    editor::MapState initialMap;
    const int initialIndex = next.initialMapIndex();
    next.revealMap(initialIndex);
    const auto result = initialMap.load(next, next.maps[initialIndex]);
    const auto root = next.data.parent_path();
    const bool migrate = interactive && editor::hasLegacyProjectSettings(root);
    if (migrate && !result.hasErrors()) {
      const auto resolution = editor::offerSettingsMigration(renderer, theme, root, &appExit);
      if (resolution != editor::MigrationResult::Completed) {
        ResourceManager::instance()->setBasepath(project.data.parent_path().string());
        if (resolution == editor::MigrationResult::Cancelled) {
          return {};
        }

        return glacier::tr("Could not merge editor into oreconfig. Check permissions, links and external changes.");
      }
    }

    progress.show(20, glacier::tr("Loading tilesets and items…"));
    const auto nextDatabase = rpgm::files::dataFile(next.data, rpgm::files::TILESETS);
    if (result.hasErrors() || !databaseEditor.tilesets().loadTilesets(nextDatabase, {}, next.documents->open(nextDatabase))) {
      ResourceManager::instance()->setBasepath(project.data.parent_path().string());
      return result.hasErrors() ? result.lastError() : glacier::tr("Could not load Tilesets.json");
    }

    if (migrate || (interactive && !next.extensionsEnabled && editor::startup::autoEnableExtensions(uiSettings.settings(), root))) {
      next.extensionsEnabled = editor::enableProjectExtensions(next.data.parent_path());
      if (!next.extensionsEnabled) {
        notify(Toast::Warning, glacier::tr("Could not enable ORE features. Check permissions for the oreconfig folder."));
      } else if (!initialMap.reloadRegions(true)) {
        notify(Toast::Warning, glacier::tr("Could not read region definitions. The existing file will be preserved."));
      }
    }

    if (hasProject()) {
      saveWorkspace();
    }

    canvas.regionOverlay.cancel();
    canvas.cancelStroke();
    editorTools.projectClosed();
    tilesetUsage.cancel();
    referenceSearch.close();
    mapWorkspace.reset();
    project = std::move(next);
    const auto& systemData = project.documents->value(rpgm::files::dataFile(project.data, rpgm::files::SYSTEM));
    projectFonts.setProject(project.data.parent_path(), systemData);
    mzProject = project.isMZ();

    if (interactive && editor::startup::remember(uiSettings.settings(), project.projectFile) && !uiSettings.save()) {
      std::cerr << glacier::tr("Could not save the last project.") << '\n';
    }

    ::ClipboardManager::instance().setMZ(mzProject);
    database = nextDatabase;
    static_cast<editor::MapState&>(canvas) = std::move(initialMap);
    canvas.resetPainter();
    canvas.restoreScroll = true;
    renderer.window().setTitle(glacier::trFormat("OpenRPGEditor - [{}]", project.displayTitle()));
    syncProjectActions();

    canvas.parallax.invalidate();
    canvas.setPreview(previewLayers.isChecked());
    mapBrowser.open(initialIndex);
    updateMap();
    // Present the populated workspace before starting the reference workers.
    progress.show(30, glacier::tr("Loading command references…"));
    project.database = rpgm::openDatabase(project.documents, project.projectFile, mzProject, &eventsIndex);
    editor::configureJsonFormat(uiSettings.settings(), project.data.parent_path(), project.database ? project.database->config.serializeToJson() : glacier::Settings::Json{});

    if (project.database && project.database->plugins) {
      project.characterShift = editor::previewCharacterShift(*project.database->plugins, project.data.parent_path()).value_or(6);
      canvas.tiles.characterShift = project.characterShift;
    }

    if (!mapWorkspace.open()) {
      return mapWorkspace.error();
    }

    referenceSearch.setSource(
        project, canvas,
        [&](int id) -> const editor::Json* {
          auto& document = mapWorkspace.document();
          return document.mapModified(id) ? document.map(id) : nullptr;
        },
        [&](std::string_view file, editor::Json& scratch) {
          return databaseEditor.stagedRecords(file, scratch);
        });
    if (interactive) {
      errors.check().clear();
      gitDialog.setProject(root);
      syncGit();
    }

    restoreWorkspace(project.data.parent_path());
    if (commandLine.zoomPercent > 0) {
      canvas.zoomTo(commandLine.zoomPercent / editor::MapZoom::PERCENT_PER_STEP);
    }

    databaseEditor.bindDatabase(nextDatabase, &eventsIndex);
    debugger.setProject(project.data);
    editorTools.projectOpened();
    projectOpened = true;
    progress.finish();
    return {};
  };

  const auto reloadProject = [&](const std::string& title, const std::string& failure, const std::string& success) {
    if (!canChangeProject()) {
      return;
    }

    const int currentMap = canvas.entry.id;
    const int mapPage = canvas.events ? 0 : 1;
    const int activePage = databaseActive ? 2 : mapPage;
    const int selectedEvent = selectedId();
    std::unordered_map<int, glacier::Vec2> positions;
    for (const auto& map : project.maps) {
      positions.emplace(map.id, glacier::Vec2{.x = map.scrollX, .y = map.scrollY});
    }

    positions.insert_or_assign(currentMap, mapWorkspace.center());
    const auto path = project.projectFile.empty() ? project.data.parent_path() : project.projectFile;
    const auto error = loadProject(path);
    if (!projectOpened) {
      notice.show(title, failure, error.empty() ? tr("Reopen the project to see the updated files.") : error);
      return;
    }

    if (project.indexOfMap(currentMap) >= 0 && canvas.entry.id != currentMap) {
      mapWorkspace.select(currentMap);
    }

    for (auto& map : project.maps) {
      if (const auto found = positions.find(map.id); found != positions.end()) {
        map.scrollX = found->second.x;
        map.scrollY = found->second.y;
      }
    }

    if (const auto found = positions.find(canvas.entry.id); found != positions.end()) {
      canvas.entry.scrollX = found->second.x;
      canvas.entry.scrollY = found->second.y;
      canvas.restoreScroll = true;
    }

    if (canvas.entry.id == currentMap) {
      updateEvents(selectedEvent);
    }

    show(activePage);
    notify(Toast::Success, success);
  };

  const auto pollGit = [&] {
    gitDialog.poll();
    syncGit();
    if (!pulled) {
      if (!gitDialog.busy()) {
        pulling = false;
      }

      return;
    }

    // Reload after the completion signal returns, never inside a worker callback.
    pulled = false;
    pulling = false;
    gitDialog.setOpen(false);
    reloadProject(tr("Git"), tr("The pull finished, but the project could not be reloaded."), tr("Pulled changes and reloaded the project."));
  };

  const auto finishChecks = [&] {
    const bool changed = errors.check().changed();
    errors.check().clear();
    if (changed) {
      reloadProject(tr("Error Checking"), tr("The fixes were saved, but the project could not be reloaded."), tr("Applied fixes and reloaded the project."));
    }
  };

  enableExtensions.triggered.connect([&](bool) {
    if (!hasProject() || project.extensionsEnabled || !canChangeProject()) {
      return;
    }

    const auto root = project.data.parent_path();
    notice.askToEnableExtensions([&, root] {
      if (root != project.data.parent_path() || !canChangeProject()) {
        return;
      }

      if (!editor::enableProjectExtensions(root)) {
        notify(Toast::Error, glacier::tr("Could not enable ORE features. Check permissions for the oreconfig folder."));
        return;
      }

      editor::startup::rememberExtensions(uiSettings.settings(), root, true);
      if (uiSettings.settings().isDirty() && !uiSettings.save()) {
        notify(Toast::Warning, tr("Could not save the new project preferences."));
      }

      const auto path = project.projectFile.empty() ? root : project.projectFile;
      if (const auto error = loadProject(path); !error.empty()) {
        notify(Toast::Error, error);
      } else if (projectOpened) {
        show(page);
      }
    });
  });

  const auto openChosenProject = [&](const std::filesystem::path& path) {
    if (!canChangeProject()) {
      return;
    }

    if (const auto error = loadProject(path); !error.empty()) {
      notice.show(glacier::tr("Open Project"), glacier::tr("Could not open this project."), error);
      return;
    }

    if (!projectOpened) {
      return;
    }

    palette.selectPage(0);
    show(page);
    notify(Toast::Success, glacier::trFormat("Opened {}", project.displayTitle()));
    openPackage(-1);
  };

  picker.accepted.connect([&] {
    openChosenProject(picker.selectedPath());
  });

  newProject.accepted.connect([&] {
    if (interactive) {
      newProject.remember(uiSettings.settings());
    }

    openChosenProject(newProject.selectedPath());
    if (interactive && uiSettings.settings().isDirty() && !uiSettings.save()) {
      notify(Toast::Warning, tr("Could not save the new project preferences."));
    }
  });

  const auto updatePluginActions = [&] {
    editorTools.updatePluginActions(databaseEditor, drawTools, pluginTools, brushes, pencil, *draw, canvas.pluginBrush, [&] {
      canvas.painting.shadowPen = false;
      regionTools.setPolygon(false);
      show(1);
    });
  };

  // Include installed tools in the first frame, even while the saved project opens.
  if (interactive) {
    updatePluginActions();
  }

  std::string startupError;
  if (chooseAtStartup) {
    if (interactive && !fileDialog && !createAtStartup) {
      source = editor::startup::lastProject(uiSettings.settings());
      if (!source.empty()) {
        startupError = loadProject(source);
      } else if (!uiSettings.settings().value("lastProject").empty()) {
        startupError = glacier::tr("The last project is unavailable. Choose File > Open Project to continue.");
      }
    }
  } else if (const auto error = loadProject(source); !error.empty()) {
    std::cerr << error << '\n';
    return 1;
  }

  if (appExit.confirmed()) {
    return 0;
  }

  if (hasProject()) {
    palette.selectPage(args.has("--regions") ? 5 : 0);
  }

  openPackage(commandLine.packagePage);
  if ((args.has("--nwjs-manager") && !chooseRuntime()) || (args.has("--downloads") && !downloadDialog.open())) {
    std::cerr << tr("Could not open the requested NW.js window.") << '\n';
    return 1;
  }
  if (args.has("--about")) {
    about.trigger();
  }

  if (gameDebug && !debugger.open()) {
    return 1;
  }

  if (args.has("--fonts")) {
    preferences.open(current, 3);
  }

  if (args.has("--settings")) {
    preferences.open(current, 1);
  }

  auto eventConnection = eventList.rowSelected.connectScoped([&](int row) {
    canvas.eventInput.selected = row;
    if (!refreshingMarker && row >= 0 && !canvas.events) {
      show(0);
    }
  });

  if (!startupError.empty()) {
    notify(Toast::Warning, startupError);
  } else if (!hasProject()) {
    status.showMessage(glacier::tr("No project open"));
  }

  show(page);
  if (hasProject() && commandLine.category >= 0 && (commandLine.category < editor::DatabasePages::STANDARD_CATEGORIES || databaseEditor.categoryAvailable(commandLine.category))) {
    show(databasePage);
    if (editor::EditorCommandLine::DATABASE_MODES[commandLine.category] == "--items") {
      if (!databaseEditor.showItems(commandLine.itemId)) {
        notice.show(glacier::tr("Items"), glacier::tr("Could not load Items.json."), {});
      }
    } else {
      databaseEditor.showCategory(commandLine.category);
    }
  }

  if (hasProject() && args.has("--event") && !notice.isOpen()) {
    show(0);
    if (!selectedId()) {
      canvas.eventInput.cursorCell = 0;
    }

    openEvent(!selectedId());
  }

  if (hasProject() && args.has("--directions")) {
    show(databasePage);
    databaseEditor.tilesets().selectMode(editor::Mode::Direction);
  }

  if (createAtStartup) {
    createProject.trigger();
  } else if (fileDialog) {
    openProject.trigger();
  }

  glacier::Vec2 pointer{};
  std::unordered_map<glacier::dock::DockWidget*, glacier::Vec2> floatingPointers;
  // Navigate drafts without dispatching project replacement or destructive map edits.
  const auto navigateEvents = [&](glacier::dock::DockWidget* source, const InputEvent& event) {
    const auto targets = [&](glacier::dock::DockWidget& dock) {
      return source ? source == &dock : !dock.isFloating() && docks.isDockActive(&dock);
    };

    const bool list = targets(mapPanel);
    const bool map = targets(mapDock);
    if (!list && !map) {
      return;
    }

    auto& cursor = source ? floatingPointers[source] : pointer;
    const glacier::Vec2 point{.x = event.x, .y = event.y};
    if (event.type == InputEventType::MouseMove) {
      cursor = point;
    }

    if (map) {
      canvas.layoutZoom();
      if (canvas.viewport.pan(event) || canvas.zoomOverlay.handleEvent(event, true)) {
        return;
      }

      if (event.type == InputEventType::MouseWheel && event.control && canvas.viewport.view().contains(cursor)) {
        canvas.handle(event, cursor);
        return;
      }

      if (canvas.viewport.handle(event, cursor)) {
        return;
      }
    }

    if (list) {
      if (eventList.handleScrollBarEvent(event)) {
        return;
      }

      if (event.type == InputEventType::MouseMove) {
        eventList.handleMouseMove(point);
      } else if (event.type == InputEventType::MouseWheel) {
        eventList.handleWheel(event.y, cursor);
      }
    }

    if (event.type == InputEventType::KeyEnter) {
      canvas.eventInput.activateEventTile();
      return;
    }

    if (map && canvas.eventInput.pressEventTile(event, canvas, canvas.viewport, canvas.tileWidth(), false)) {
      return;
    }

    if (!list || event.type != InputEventType::MouseDown || event.button != 1 || !eventList.geometry().contains(point)) {
      return;
    }

    const int row = eventList.rowAt(point);
    if (row >= 0 && eventList.isRowEnabled(row)) {
      eventList.setSelectedRow(row);
      eventList.scrollToRow(row);
      canvas.eventInput.selected = row;
      canvas.revealEvent(row);
      if (event.clicks >= 2) {
        openEvent(false);
      }
    }
  };

  auto content = [&](glacier::dock::DockWidget* source, const InputEvent& e) {
    if (!hasProject() || placement.isOpen()) {
      return;
    }

    if (source == &mapDock && editor::CommandMenu::dispatch(canvas.eventMenu, e)) {
      return;
    }

    if (source == &mapDock && (e.type == InputEventType::KeyUndo || e.type == InputEventType::KeyRedo)) {
      databaseActive = false;
      restoreMapHistory(e.type == InputEventType::KeyRedo);
      return;
    }

    if (source != nullptr && dispatchFunctionKey(e)) {
      return;
    }

    if (source != nullptr && e.type == InputEventType::KeySave && (source == &databaseDock || source == &mapDock)) {
      if (!databaseEditor.editingOverlay() && !databaseEditor.checkingReferences()) {
        databaseActive = source == &databaseDock;
        save.trigger();
      }

      return;
    }

    glacier::Vec2 pos{e.x, e.y};
    if (source && e.type == InputEventType::MouseMove) {
      floatingPointers[source] = pos;
    }

    const auto targets = [&](glacier::dock::DockWidget& dock) {
      return source ? source == &dock : !dock.isFloating() && docks.isDockActive(&dock);
    };

    if (targets(mapDock) && canvas.viewport.pan(e)) {
      databaseActive = false;
      return;
    }

    const bool browser = targets(maps);
    const bool inside = browser && mapBrowser.widget().geometry().contains(pos);
    if (e.type == InputEventType::MouseDown && !inside && mapBrowser.focused() && !mapBrowser.menuOpen()) {
      mapBrowser.handle({.type = InputEventType::FocusLost});
    }

    if (browser && !canvas.editing()) {
      if (inside && e.type == InputEventType::MouseDown && databaseActive) {
        show(canvas.events ? 0 : 1);
      }

      if ((mapBrowser.menuOpen() || inside || mapBrowser.focused() || e.type == InputEventType::KeyFind || e.type == InputEventType::KeyFindNext || e.type == InputEventType::MouseMove ||
           e.type == InputEventType::MouseWheel || e.type == InputEventType::MouseUp) &&
          mapBrowser.handle(e)) {
        return;
      }
    }

    if ((e.type == InputEventType::KeyCharacter || e.type == InputEventType::KeyInput) && project.extensionsEnabled && !canvas.events && canvas.prisonMode &&
        canvas.layerIndex == ::TilePainter::skRegionLayer && (targets(mapDock) || targets(mapPanel)) && !databaseActive && !mapBrowser.focused() && !mapBrowser.menuOpen() && !canvas.zoomBlocked() &&
        regionTools.handleShortcut(e)) {
      return;
    }

    if (targets(databaseDock)) {
      if (e.type == InputEventType::MouseDown && databaseEditor.geometry().contains(pos)) {
        databaseActive = true;
      }

      databaseEditor.handle(renderer, e);
    }

    if (targets(mapDock)) {
      if (e.type == InputEventType::MouseDown && canvas.geometry().contains(pos)) {
        databaseActive = false;
      }

      if (canvas.restoreScroll) {
        canvas.layoutViewport();
      }

      canvas.layoutZoom();
      const bool keyboard = !databaseActive && !mapBrowser.focused();
      if (canvas.zoomOverlay.handleEvent(e, keyboard)) {
        return;
      }

      const auto at = source != nullptr ? floatingPointers[source] : pointer;
      if (keyboard && !canvas.zoomBlocked()) {
        if (const auto step = canvas.mapZoom.shortcut(e)) {
          canvas.mapZoom.clearWheel();
          if (canvas.viewport.view().contains(at)) {
            canvas.zoomTo(*step, at);
          } else {
            canvas.zoomTo(*step);
          }

          return;
        }
      }

      canvas.handle(e, at);
      if (!canvas.events && canvas.prisonMode && !canvas.painting.shadowPen && e.type == InputEventType::MouseDown && e.button == 3 && (!canvas.regionOverlay.enabled || canvas.layerIndex != 5) &&
          canvas.viewport.view().contains(pos)) {
        palette.sample(canvas.brush);
        if (canvas.layerIndex == 5) {
          regionTools.setRegion(canvas.brush, canvas.regions);
        }
      }
    }

    auto route = [&](glacier::dock::DockWidget& dock, auto& widget) {
      if (source ? source != &dock : (!docks.isDockActive(&dock) || dock.isFloating())) {
        return;
      }

      if constexpr (requires { widget.handleScrollBarEvent(e); }) {
        if (widget.handleScrollBarEvent(e)) {
          return;
        }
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

    if (canvas.events) {
      route(mapPanel, eventList);
      if (targets(mapPanel) && e.type == InputEventType::MouseDown && e.button == 1 && eventList.isRowEnabled(eventList.rowAt(pos))) {
        databaseActive = false;
        canvas.revealEvent(canvas.eventInput.selected);
        if (e.clicks >= 2) {
          openEvent(false);
        }
      }

      if ((targets(mapDock) || targets(mapPanel)) && !databaseActive && !mapBrowser.focused() && canvas.prisonMode) {
        if (e.type == InputEventType::KeyEnter) {
          openEvent(!selectedId());
        }

        if (e.type == InputEventType::KeyDelete && selectedId()) {
          removeEvent.trigger();
        }
      }
    } else if (source ? source == &mapPanel : docks.isDockActive(&mapPanel) && !mapPanel.isFloating()) {
      palette.handle(e, source ? floatingPointers[source] : pointer);
    }

    route(properties, fields);
  };

  auto periodStart = Clock::now();
  std::string fps = glacier::tr("— FPS");
  std::array<std::vector<double>, 3> samples;
  if (profile) {
    for (auto& series : samples) {
      series.reserve(1000);
    }
  }

  std::string undoLabel;
  std::string redoLabel;
  const auto refreshDocumentActions = [&] {
    load.setEnabled(hasProject() && (!databaseActive || databaseEditor.canChangeDocument()));
    const auto action = [&](bool forward) -> editor::MapPaintInput::HistoryAction {
      if (!hasProject()) {
        return {};
      }

      if (databaseActive) {
        return {.enabled = forward ? databaseEditor.canRedo() : databaseEditor.canUndo(), .label = {}};
      }

      const auto local = localHistory(forward);
      if (treeHistory(forward, local.enabled)) {
        return {.enabled = true, .label = {}};
      }

      return local;
    };

    const auto [canUndo, previous] = action(false);
    const auto [canRedo, next] = action(true);
    if (undoLabel != previous) {
      undoLabel = previous;
      undo.setToolTip(undoLabel.empty() ? glacier::tr("Undo the last edit") : glacier::trFormat("Undo {}", undoLabel));
    }

    if (redoLabel != next) {
      redoLabel = next;
      redo.setToolTip(redoLabel.empty() ? glacier::tr("Redo the last undone edit") : glacier::trFormat("Redo {}", redoLabel));
    }

    undo.setEnabled(canUndo);
    redo.setEnabled(canRedo);
  };

  unsigned completed = 0;
  bool submitted = false;

  // Installed Glacier versions without worker presentation still run the
  // same preview clock and use the regular synchronous frame path.
  const auto pending = [](const auto& target) {
    if constexpr (requires { target.presentationPending(); }) {
      return target.presentationPending();
    }

    return false;
  };

  const auto present = [interactive](auto& target) {
    if constexpr (requires { target.endFrameAsync(); }) {
      if (interactive) {
        target.endFrameAsync();
        return;
      }
    }

    target.endFrame();
  };

  unsigned frames = 0;
  Clock::time_point benchmarkStart{};
  const auto editorModal = [&] {
#if ORE_LIVE_LAYOUTS
    if (formPicker.isOpen()) {
      return true;
    }
#endif
    return lcfDialog.isOpen() || runtimeDialog.isOpen() || downloadDialog.isOpen() || mapWorkspace.isOpen() || referenceSearch.isOpen() || errors.isOpen() || gitDialog.isOpen() ||
           placement.isOpen() || regionEditor.isOpen() || eventEditors.embedded() != nullptr || package.isOpen() || preferences.isOpen() || notice.isOpen() || picker.isOpen() || newProject.isOpen();
  };

  appExit.inspect = [&] {
    const bool dialog = editorModal() || eventEditors.isOpen() || (hasProject() && databaseEditor.editingOverlay()) || windows.windowCount() != 0;
    return editor::EditorExit::State{.project = hasProject() ? project.displayTitle() : std::string{}, .modified = hasProject() && unsaved(), .dialog = dialog};
  };
  appExit.writing = [&] {
    return gitDialog.writing();
  };
  appExit.save = [&] -> std::optional<std::string> {
    if (databaseEditor.isModified()) {
      const auto previous = publishedTilesets();
      if (!databaseEditor.save(database)) {
        if (databaseEditor.checkingReferences()) {
          return std::nullopt;
        }

        return databaseEditor.error().empty() ? tr("Could not save the database.") : databaseEditor.error();
      }

      refreshPlayer();
      refreshMapTiles(previous);
    }

    canvas.document.commit();
    canvas.painting.commit();
    if (mapWorkspace.isModified() && !mapWorkspace.saveForExit()) {
      return mapWorkspace.error().empty() ? tr("Could not save the maps.") : mapWorkspace.error();
    }

    return std::string{};
  };

  do {
    const auto frameStart = Clock::now();
    if (profile && frames == 60) {
      benchmarkStart = frameStart;
    }

    pollTranslations(frameStart);
    downloads.poll();
    if (appExit.waiting()) {
      gitDialog.poll();
      appExit.poll();
      if (appExit.confirmed()) {
        break;
      }

      if (appExit.waiting()) {
        status.showMessage(databaseEditor.checkingReferences() ? tr("Checking tileset references… Press Esc to cancel.") : tr("Waiting for Git to finish…"));
      } else {
        status.clearMessage();
      }
    } else if (!appExit.active()) {
      pollGit();
      runtimeDialog.poll();
      downloadDialog.poll();
      openRuntime.setEnabled(!canvas.editing());
      openDownloads.setEnabled(!canvas.editing());
      play.setEnabled(canPlay());
      stopPlay.setEnabled(playTest.running());
      errors.poll();
      findReferences.setEnabled(hasProject() && !canvas.editing() && !gitDialog.writing());
      updatePluginActions();
    }

    const auto elapsed = std::chrono::duration<double>(frameStart - periodStart).count();
    if (elapsed >= .5 && completed) {
      fps = glacier::trFormat("{:.0f} FPS", completed / elapsed);
      periodStart = frameStart;
      completed = 0;
    }

    const auto metrics = renderer.window().displayMetrics();
    float w = metrics.logicalViewportWidth();
    float h = metrics.logicalViewportHeight();
    layoutMain(w, h);
    const glacier::Rect viewport{0, 0, w, h};
    runtimeDialog.layout(viewport);
    downloadDialog.layout(viewport);
    preferences.layout(viewport);

    const bool editingTiles = databaseActive;
    previewState.setEnabled(hasProject() && !canvas.prisonMode);
    const bool editingEvents = hasProject() && !databaseActive && canvas.events && canvas.prisonMode;
    editEvent.setEnabled(editingEvents && selectedId() > 0);
    removeEvent.setEnabled(editingEvents && selectedId() > 0);
    insertTemplate.setEnabled(editingEvents && canPlace(canvas.eventInput.cursorCell));
    saveTemplate.setEnabled(editingEvents && canUseTemplates() && selectedId() > 0);
    newEvent.setEnabled(editingEvents && canvas.eventInput.cursorCell >= 0 && selectedId() == 0);
    refreshDocumentActions();
    if (!hasProject()) {
      status.setSections({});
    } else if (editingTiles) {
      status.setSections({std::string(databaseEditor.name()), databaseEditor.categoryTitle(), fps});
    } else {
      status.setSections({
          glacier::trFormat("{} × {} tiles", canvas.document.width, canvas.document.height),
          std::format("{}%", canvas.mapZoom.percent()),
          canvas.modeText(),
          fps,
      });
    }

    const bool creating = newProject.isOpen();
    if (!appExit.active()) {
      newProject.poll();
    }

    const bool choosing = picker.isOpen();
    picker.poll();
    InputEvent event{};
    while (!appExit.confirmed() && renderer.window().pollEvent(event)) {
      if (databaseEditor.checkingReferences()) {
        if (event.type != InputEventType::KeyEscape && event.type != InputEventType::Quit) {
          continue;
        }

        databaseEditor.cancelReferenceCheck();
        appExit.cancelWait();
        status.showMessage(tr("Save cancelled."));
        if (event.type == InputEventType::KeyEscape) {
          continue;
        }
      }

      if (appExit.handle(event, viewport, false)) {
        continue;
      }

      toolTips.handleEvent(event);
#if ORE_LIVE_LAYOUTS
      if (formPicker.isOpen()) {
        formPicker.handle(event);
        continue;
      }
#endif

      if (placement.isOpen()) {
        if (!canvas.placementInMap) {
          placement.handle(event, viewport);
        }

        continue;
      }

      if (regionEditor.isOpen()) {
        regionEditor.handle(renderer, event, viewport);
        continue;
      }

      if (auto* session = eventEditors.embedded()) {
        if (session->route.isOpen()) {
          session->route.handle(event, viewport);
        } else {
          session->dialog.handle(event, viewport);
        }

        continue;
      }

      if (eventEditors.isOpen() && !editorModal() && !choosing) {
        navigateEvents(nullptr, event);
        continue;
      }

      if (package.isOpen()) {
        package.handle(event, viewport);
        continue;
      }

      if (notice.isOpen()) {
        notice.handle(event, viewport);
        continue;
      }

      if (mapWorkspace.isOpen()) {
        mapWorkspace.handle(renderer, event, viewport);
        continue;
      }

      if (referenceSearch.isOpen()) {
        referenceSearch.handle(renderer, event, viewport);
        continue;
      }

      if (errors.isOpen()) {
        errors.handle(renderer, event, viewport);
        if (!errors.isOpen()) {
          finishChecks();
        }

        continue;
      }

      if (runtimeDialog.isOpen()) {
        runtimeDialog.handle(renderer, event, viewport);
        continue;
      }

      if (downloadDialog.isOpen()) {
        downloadDialog.handle(renderer, event, viewport);
        continue;
      }

      if (lcfDialog.isOpen()) {
        lcfDialog.handle(renderer, event, viewport);
        continue;
      }

      if (gitDialog.isOpen()) {
        if (!pulling && !gitDialog.writing()) {
          gitDialog.handle(renderer, event, viewport);
        }

        continue;
      }

      if (creating || newProject.isOpen()) {
        newProject.handle(renderer, event, viewport);
        continue;
      }

      if (choosing || picker.isOpen()) {
        picker.handle(event, viewport);
        continue;
      }

      if (preferences.isOpen()) {
        preferences.handle(renderer, event, viewport);
        continue;
      }

      if (!mapDock.isFloating() && editor::CommandMenu::dispatch(canvas.eventMenu, event)) {
        continue;
      }

      if (mapBrowser.menuOpen() && !maps.isFloating() && mapBrowser.handle(event)) {
        continue;
      }

      if (menu.openMenuIndex() < 0 && toasts.handle(event)) {
        continue;
      }

      if (dispatchFunctionKey(event)) {
        continue;
      }

      if (event.type == InputEventType::KeyNew || event.type == InputEventType::KeyOpen) {
        (event.type == InputEventType::KeyNew ? createProject : openProject).trigger();
        continue;
      }

      if (event.type == InputEventType::KeySave) {
        if (hasProject() && !databaseEditor.editingOverlay()) {
          save.trigger();
        }

        continue;
      }

      // Multiple history shortcuts may arrive in one frame.
      refreshDocumentActions();
      if (event.type == InputEventType::KeyUndo || event.type == InputEventType::KeyRedo) {
        if (databaseActive && databaseEditor.editingOverlay()) {
          databaseEditor.handle(renderer, event);
        } else if (!maps.isFloating() && docks.isDockActive(&maps) && mapBrowser.focused() && mapBrowser.handle(event)) {
          continue;
        } else {
          (event.type == InputEventType::KeyUndo ? undo : redo).trigger();
        }

        continue;
      }

      if (event.type == InputEventType::MouseMove) {
        pointer = {.x = event.x, .y = event.y};
      }

      if (menu.handleEvent(event)) {
        continue;
      }

      const bool wasDatabase = docks.isDockActive(&databaseDock);
      if (menu.openMenuIndex() < 0 && (tools.handleEvent(renderer, event) || docks.handleEvent(event))) {
        if (!mapDock.isFloating() && !databaseDock.isFloating() && wasDatabase != docks.isDockActive(&databaseDock)) {
          const int mapPage = canvas.events ? 0 : 1;
          show(wasDatabase ? mapPage : databasePage);
        }

        continue;
      }

      content(nullptr, event);
    }

    if (appExit.confirmed() || !renderer.window().isOpen()) {
      break;
    }

    if (databaseEditor.checkingReferences() && !appExit.active()) {
      saveDatabase();
    }

    const bool interrupt = databaseEditor.checkingReferences() || appExit.active() || editorModal() || choosing;
    const bool modal = interrupt || eventEditors.isOpen();
    if (placement.isOpen() && canvas.placementInMap && !appExit.active()) {
      docks.pollFloatingWindowEvents([&](glacier::dock::DockWidget* source, const InputEvent& event) {
        if (source == &mapDock && placement.isOpen()) {
          placement.handle(event, canvas.geometry());
        }
      });

      // A minimized or redocked map can no longer host the active dialog.
      canvas.placementInMap = placement.isOpen() && docks.hasNativeFloatingWindow(&mapDock) && !mapDock.isMinimized();
    }

    if (!interrupt && eventEditors.isOpen()) {
      docks.pollFloatingWindowEvents(navigateEvents);
    }

    if (hasProject() && !modal && docks.isDockActive(&databaseDock)) {
      databaseEditor.pollPopups();
    }

    if (!modal && !preferences.isOpen()) {
      tools.pollFloatingEvents();
      docks.pollFloatingWindowEvents(content);
    }

    if (playTest.running()) {
      playTest.poll();
      if (!playTest.running() && playTest.lastError() != editor::NWJSPlayTest::Error::None) {
        notify(Toast::Error, playTest.error());
      }
    }

    if (battleTest.running()) {
      battleTest.poll();
      if (!battleTest.running() && !battleTest.error().empty()) {
        notify(Toast::Error, battleTest.error());
      }
    }

    refreshTitles();
    if (!hasProject() || interrupt || menu.openMenuIndex() >= 0 || (!mapDock.isFloating() && !docks.isDockActive(&mapDock))) {
      canvas.zoomOverlay.cancelInput();
    }

    // Tick from the editor loop even when presentation or a hidden dock
    // prevents the map from painting. Keep other windows responsive too.
    if (hasProject()) {
      canvas.advancePreview();
    }

    auto drawn = frameStart;
    if (!pending(renderer)) {
      if (submitted) {
        ++completed;
      }

      renderer.beginFrame(theme);
      paintMain();
      tools.renderPreview(renderer, theme);
      if (!modal && !preferences.isOpen() && menu.openMenuIndex() < 0) {
        for (const auto* bar : tools.toolBars()) {
          if (!bar->isFloating()) {
            toolTips.track(*bar);
          }
        }

        if (hasProject() && !mapDock.isFloating() && docks.isDockActive(&mapDock) && canvas.zoomOverlay.expanded()) {
          toolTips.track(canvas.zoomOverlay.form());
        }
      }

      toolTips.render(renderer, theme, {.x = 0, .y = 0, .width = w, .height = h});
      if (!modal && !preferences.isOpen()) {
        toasts.render(renderer, theme, {.x = 0, .y = 26, .width = w, .height = glacier::util::max(0.F, h - 50)});
      }

      if (!modal && !preferences.isOpen() && !maps.isFloating() && docks.isDockActive(&maps)) {
        mapBrowser.renderOverlay(renderer, theme, viewport);
      }

      menu.renderOpenPopup(renderer, theme);
      preferences.layout(viewport);
      preferences.render(renderer, theme);
      picker.render(renderer, theme);
      package.render(renderer, theme);
      if (mapWorkspace.isOpen()) {
        mapWorkspace.layout(viewport);
        mapWorkspace.render(renderer, theme);
      }

      eventEditors.render(renderer, theme);
      if (!canvas.placementInMap) {
        placement.render(renderer, theme);
      }

      if (regionEditor.isOpen()) {
        regionEditor.layout(viewport);
        regionEditor.render(renderer, theme);
      }
#if ORE_LIVE_LAYOUTS
      formPicker.render(renderer, theme);
#endif
      if (referenceSearch.isOpen()) {
        referenceSearch.layout(viewport);
        referenceSearch.render(renderer, theme);
      }

      if (errors.isOpen()) {
        errors.layout(viewport);
        errors.render(renderer, theme);
      }

      if (gitDialog.isOpen()) {
        gitDialog.layout(viewport);
        gitDialog.render(renderer, theme);
      }

      newProject.layout(viewport);
      newProject.render(renderer, theme);
      runtimeDialog.layout(viewport);
      runtimeDialog.render(renderer, theme);
      downloadDialog.layout(viewport);
      downloadDialog.render(renderer, theme);
      lcfDialog.render(renderer, theme);
      notice.render(renderer, theme);
      appExit.render(renderer, theme);
      drawn = Clock::now();
      if (!snapshot.empty() && (!profile || frames == 1060)) {
        return capture();
      }

      present(renderer);

      submitted = true;
    } else {
      std::this_thread::yield();
    }

    if (hasProject() && !modal && docks.isDockActive(&databaseDock)) {
      databaseEditor.renderPopups(renderer, theme);
    }

    int cell = -1;
    if (hasProject() && !editingTiles && !canvas.zoomOverlay.contains(pointer) && canvas.viewport.view().contains(pointer)) {
      const auto origin = canvas.viewport.origin();
      const int x = int((pointer.x - origin.x) / canvas.tileWidth());
      const int y = int((pointer.y - origin.y) / canvas.tileWidth());
      if (x >= 0 && x < canvas.document.width && y >= 0 && y < canvas.document.height) {
        cell = y * canvas.document.width + x;
      }
    }

    if (!modal) {
      editorTools.update(renderer, theme, cell);
    }

    eventEditors.update(renderer, theme, appExit.active());

    if (!appExit.active()) {
      editorTools.updateDesigner(renderer, theme);
      debugger.update(renderer, theme);
      if (previewWindow.isOpen()) {
        if (!hasProject() || canvas.prisonMode) {
          previewWindow.close();
        } else {
          previewPanel.sync();
          previewWindow.update(renderer, theme, previewPanel);
        }
      }
      tools.renderFloating(renderer, theme);
    }

    if (appExit.active() || (placement.isOpen() && !canvas.placementInMap)) {
      // A transient dock can stay above its parent even when the parent has focus.
      // The regular floating pass restores only visible, non-minimized docks on cancel.
      for (const auto* dock : {&mapPanel, &maps, &properties, &mapDock, &databaseDock}) {
        if (auto* window = docks.floatingWindowFor(dock); window != nullptr) {
          window->setVisible(false);
        }
      }
    } else {
      docks.renderFloatingWindows(renderer, theme);
    }

    if (profile && ++frames > 60 && frames <= 1060) {
      using Micros = std::chrono::duration<double, std::micro>;
      samples[0].push_back(canvas.mapMicros);
      samples[1].push_back(Micros(drawn - frameStart).count());
      const auto presented = Clock::now();
      samples.at(2).push_back(Micros(presented - frameStart).count());
      if (frames == 1060) {
        const auto& durations = samples.at(2);
        const double seconds = std::chrono::duration<double>(presented - benchmarkStart).count();
        const auto slow = std::ranges::count_if(durations, [](double micros) {
          return micros > 2000.0;
        });

        std::println("{}", glacier::trFormat("Average FPS {:.1f}, frames over 2 ms {} / {}", static_cast<double>(durations.size()) / seconds, slow, durations.size()));

        const std::array names{glacier::tr("Map CPU"), glacier::tr("Frame CPU before submission"), glacier::tr("Full frame including presentation")};
        for (size_t i = 0; i < samples.size(); ++i) {
          auto& values = samples[i];
          std::ranges::sort(values);
          std::println("{}", glacier::trFormat("{} in us  median {:.1f}  p95 {:.1f}  worst {:.1f}", names[i], values[500], values[949], values.back()));
        }

        std::println("{}", glacier::trFormat("Vertices {}  commands {}  over budget {} / 1000", renderer.drawList().vertices.size(), renderer.drawList().commands.size(),
                                             std::ranges::count_if(samples[2], [](double us) {
                                               return us > 100;
                                             })));
        if (snapshot.empty()) {
          return 0;
        }
      }
    }

    if (smoke) {
      return docks.isDockActive(&mapPanel) && maps.geometry().height > mapPanel.geometry().height ? 0 : 1;
    }
  } while (renderer.window().isOpen());
  saveWorkspace();
  canvas.regionOverlay.cancel();
  canvas.cancelStroke();
  editorTools.projectClosed();
}
