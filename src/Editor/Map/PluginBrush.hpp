#pragma once

#include "Database/TileHelper.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/Glacier.hpp"

#include "Editor/Map/Tilemap/TilePainter.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
// A plugin can paint during begin and move. Keep all those writes in the
// preview until end succeeds, so cancellation cannot dirty the map.
class PluginBrush {
public:
  PluginBrush() = default;
  PluginBrush(const PluginBrush&) = delete;
  PluginBrush& operator=(const PluginBrush&) = delete;

  using Tools = ore::script::PluginMapTools;
  using Phase = Tools::Phase;

  std::function<void(const MapDocument::Stroke&, const std::string&, bool)> applyTiles;

  // Bound documents and painter belong to the canvas and must outlive the brush.
  void bindMap(const std::array<MapDocument, ::TilePainter::skRegionLayer>& layers, const MapDocument& regions) {
    cancel();
    for (std::size_t plane = 0; plane < layers.size(); ++plane) {
      m_documents.at(plane) = &layers.at(plane);
    }

    m_documents.at(::TilePainter::skRegionLayer) = &regions;
    m_stroke.readTile = [this](int column, int row, int layer) {
      const auto& document = *m_documents.at(layer);
      if (column >= document.width || row >= document.height) {
        return 0;
      }

      if (m_drawing && !m_stroke.eraseOrder.empty()) {
        collectBrush();
      }

      const int index = (row * document.width) + column;
      if (layer < ::TilePainter::skShadowLayer && m_previewBrush) {
        if (const auto edit = m_pending.find(index); edit != m_pending.end()) {
          return previewStack(index, edit->second).at(layer);
        }
      }

      return stagedTile(index, layer);
    };
  }

  void bindPainter(TilePainter& painter, std::function<void()> changed = {}) {
    cancel();
    m_painter = &painter;
    m_applyWrites = {};
    m_stroke.writeTile = {};
    m_selectedLayer = [&painter] {
      return painter.selectedLayer();
    };
    m_previewBrush = [&painter](TilePainter::TileStack& tiles, int tile) {
      painter.previewBrush(tiles, tile);
    };
    m_stamp = [&painter, changed = std::move(changed)](const MapDocument::Stroke& cells, const std::string& label, bool exact) {
      if (painter.stamp(cells, label, exact) && changed) {
        changed();
      }
    };
  }

  void bindPainter(TilePainter& painter, MapDocument& regions, std::function<void()> changed = {}) {
    bindPainter(painter, changed);
    painter.bindRegions(regions);
    m_applyWrites = [this, &painter, changed = std::move(changed)](const std::string& label) {
      if (flushBrush() && painter.applyWrites(m_writes, m_regions, label, m_exact, m_stroke.regionMode) && changed) {
        changed();
      }
    };

    m_stroke.writeTile = [this](int index, int layer, int value, unsigned mask) {
      if (!m_drawing) {
        return true;
      }

      collectBrush();
      if (layer == ::TilePainter::skRegionLayer) {
        m_regions[index] = value;
        return true;
      }

      if (m_writes.size() >= MAX_WRITES) {
        return false;
      }

      if (layer < ::TilePainter::skShadowLayer && !flushCell(index)) {
        return false;
      }

      if (layer < ::TilePainter::skShadowLayer && (!m_stroke.tileLayer || layer == m_stroke.tileLayer)) {
        if (const auto mark = m_flushed.find(index); mark != m_flushed.end() && (m_stroke.tileLayer || stagedTile(index, layer) == mark->second)) {
          mark->second = value;
        }
      }

      m_planes.at(layer)[index] = value;
      m_writes.push_back({.index = index, .layer = layer, .value = value, .shadowMask = mask});
      return true;
    };
  }

  void select(ore::script::PluginUi* plugin = nullptr, Tools::Tool tool = {}) {
    cancel();
    m_plugin = plugin;
    m_tool = std::move(tool);
    m_revision = plugin ? plugin->revision() : 0;
  }

  bool belongsTo(const ore::script::PluginUi& plugin) const {
    return m_plugin == &plugin;
  }

  bool selected() const {
    return m_plugin && m_plugin->revision() == m_revision;
  }

  bool drawing() const {
    return m_drawing && selected() && current();
  }

  void cancel() {
    if (m_drawing && selected()) {
      m_plugin->stroke(m_tool.id, Phase::Cancel, m_stroke);
    }

    reset();
  }

  bool handle(const glacier::render::InputEvent& event, int index, MapDocument& layer, int brush, bool regionMode, int quarterX = -1, int quarterY = -1) {
    using enum glacier::render::InputEventType;
    if (!selected()) {
      if (m_drawing || m_hovering) {
        reset();
      }

      return false;
    }

    if (event.type == MouseDown && event.button == 3) {
      const bool wasDrawing = m_drawing;
      cancel();
      return wasDrawing;
    }

    if (event.type == MouseMove && m_drawing && event.leftButtonHeld == false) {
      cancel();
      return true;
    }

    const bool begin = event.type == MouseDown && event.button == 1;
    if (begin) {
      cancel();
    }

    if (layer.width <= 0 || layer.height <= 0 || (m_drawing && !matches(layer, regionMode))) {
      cancel();
      return true;
    }

    const bool release = event.type == MouseUp && event.button == 1;
    if (index < 0 || index >= layer.count) {
      if (!m_drawing) {
        reset();
        return true;
      }

      // Keep the last valid point when the pointer leaves the map.
      if (!release) {
        return true;
      }

      index = m_stroke.y * layer.width + m_stroke.x;
      quarterX = m_stroke.quarterX;
      quarterY = m_stroke.quarterY;
    }

    const int x = index % layer.width;
    const int y = index / layer.width;
    if (quarterX < 0 || quarterY < 0) {
      quarterX = x * 2;
      quarterY = y * 2;
    }

    const bool moved = m_tool.usesQuarters ? m_stroke.quarterX != quarterX || m_stroke.quarterY != quarterY : m_stroke.x != x || m_stroke.y != y;
    if (!m_drawing) {
      if (!begin && event.type != MouseMove) {
        return true;
      }

      if (!begin && m_hovering && !moved && m_brush == brush && matches(layer, regionMode)) {
        return true;
      }

      m_stroke.clearResults();
      m_hovering = !begin;
      m_target = &layer;
      m_layerRevision = layer.revision();
      if (m_painter != nullptr) {
        m_mode = m_painter->mode();
      }

      for (std::size_t plane = 0; plane < m_documents.size(); ++plane) {
        if (const auto* document = m_documents.at(plane)) {
          m_revisions.at(plane) = document->revision();
        }
      }

      m_brush = brush;
      m_exact = event.shift;
      m_stroke.startQuarterX = m_stroke.quarterX = quarterX;
      m_stroke.startQuarterY = m_stroke.quarterY = quarterY;
      m_stroke.startX = m_stroke.x = x;
      m_stroke.startY = m_stroke.y = y;
      m_stroke.mapWidth = layer.width;
      m_stroke.mapHeight = layer.height;
      m_stroke.hasSelection = brush >= 0;
      if (m_tool.needsSelection && !m_stroke.hasSelection) {
        return true;
      }

      m_stroke.regionMode = regionMode;
      m_stroke.tileLayer = m_selectedLayer ? m_selectedLayer() : std::nullopt;
      m_stroke.region = regionMode ? brush : 0;
      m_drawing = begin;
    } else if (!release && (event.type != MouseMove || !moved)) {
      return true;
    }

    m_stroke.previousQuarterX = m_stroke.quarterX;
    m_stroke.previousQuarterY = m_stroke.quarterY;
    m_stroke.quarterX = quarterX;
    m_stroke.quarterY = quarterY;
    m_stroke.previousX = m_stroke.x;
    m_stroke.previousY = m_stroke.y;
    m_stroke.x = x;
    m_stroke.y = y;
    const auto phase = begin ? Phase::Begin : release ? Phase::End : m_drawing ? Phase::Move : Phase::Hover;
    if (!m_plugin->stroke(m_tool.id, phase, m_stroke)) {
      cancel();
      return true;
    }

    if (m_drawing) {
      collectBrush();
    }

    if (release) {
      const auto label = m_tool.undoText.empty() ? glacier::tr("Paint Tiles") : m_tool.undoText;
      const auto& stamp = applyTiles ? applyTiles : m_stamp;
      if (m_applyWrites && (!m_writes.empty() || (!regionMode && !m_regions.empty()))) {
        m_applyWrites(label);
      } else if (!regionMode && stamp) {
        stamp(m_pending, label, m_exact);
      } else {
        layer.applyStroke(regionMode ? m_regions : m_pending, label);
      }

      reset();
    }

    return true;
  }

  template <typename Draw>
  void preview(int brush, Draw draw) const {
    if (!selected() || (!m_hovering && !m_drawing) || !current()) {
      return;
    }

    const auto drawMarks = [&](const MapDocument::Stroke& marks) {
      for (const auto& [index, value] : marks) {
        draw(index % m_stroke.mapWidth, index / m_stroke.mapWidth, value == TilePainter::ERASE ? 0 : value);
      }
    };

    drawMarks(m_flushed);
    drawMarks(m_stroke.regionMode ? m_regions : m_pending);

    for (const auto& cell : m_stroke.preview) {
      if (valid(cell)) {
        draw(cell.x, cell.y, m_stroke.paintPreview ? (m_drawing ? m_brush : brush) : -1);
      }
    }
  }

private:
  [[nodiscard]] bool current() const {
    if (!m_stroke.regionMode && m_painter != nullptr && m_mode != m_painter->mode()) {
      return false;
    }

    for (std::size_t plane = 0; plane < m_documents.size(); ++plane) {
      const auto* document = m_documents.at(plane);
      if (document != nullptr && document->revision() != m_revisions.at(plane)) {
        return false;
      }
    }

    return true;
  }

  [[nodiscard]] bool matches(const MapDocument& layer, bool regionMode) const {
    return m_target == &layer && m_layerRevision == layer.revision() && m_stroke.regionMode == regionMode && current();
  }

  void collectBrush() {
    auto& cells = m_stroke.regionMode ? m_regions : m_pending;
    m_stroke.visitEdits([&](const Tools::Cell& cell, bool removing) {
      if (!valid(cell) || (!removing && !m_stroke.hasSelection)) {
        return;
      }

      const int index = (cell.y * m_stroke.mapWidth) + cell.x;
      if (!m_flushed.empty()) {
        m_flushed.erase(index);
      }

      if (removing) {
        cells[index] = !m_stroke.regionMode && (m_stamp || applyTiles) ? TilePainter::ERASE : 0;
      } else {
        cells[index] = m_brush;
      }
    });

    m_stroke.paint.clear();
    m_stroke.erase.clear();
    m_stroke.eraseOrder.clear();
  }

  [[nodiscard]] int stagedTile(int index, int layer) const {
    const auto& pending = layer == ::TilePainter::skRegionLayer ? m_regions : m_planes.at(layer);
    if (const auto entry = pending.find(index); entry != pending.end()) {
      return entry->second;
    }

    const auto* document = m_documents.at(layer);
    return document != nullptr && index < document->count ? document->cells().at(index) : 0;
  }

  [[nodiscard]] TilePainter::TileStack previewStack(int index, int tile) const {
    TilePainter::TileStack tiles{};
    for (int layer = 0; layer < ::TilePainter::skShadowLayer; ++layer) {
      tiles.at(layer) = stagedTile(index, layer);
    }

    m_previewBrush(tiles, tile);
    return tiles;
  }

  // Only an explicit tile write to the same stack depends on the pending brush.
  // Flushing unrelated cells would let a second pass erase another layer.
  bool flushCell(int index) {
    const auto pending = m_pending.find(index);
    if (pending == m_pending.end()) {
      return true;
    }

    if (m_writes.size() + 1 >= MAX_WRITES) {
      return false;
    }

    const auto tile = pending->second;
    m_writes.push_back({.index = index, .layer = {}, .value = tile});
    const auto tiles = previewStack(index, tile);
    for (int layer = 0; layer < ::TilePainter::skShadowLayer; ++layer) {
      if (tiles.at(layer) != stagedTile(index, layer)) {
        m_planes.at(layer)[index] = tiles.at(layer);
      }
    }

    m_flushed.insert(m_pending.extract(pending));
    return true;
  }

  bool flushBrush() {
    if (m_pending.size() > MAX_WRITES - m_writes.size()) {
      return false;
    }

    for (const auto& [index, tile] : m_pending) {
      m_writes.push_back({.index = index, .layer = {}, .value = tile});
    }

    return true;
  }

  bool valid(const Tools::Cell& cell) const {
    return cell.x >= 0 && cell.x < m_stroke.mapWidth && cell.y >= 0 && cell.y < m_stroke.mapHeight;
  }

  void reset() {
    m_target = nullptr;
    m_drawing = false;
    m_hovering = false;
    m_stroke.clearResults();
    m_pending.clear();
    m_flushed.clear();
    m_writes.clear();
    m_regions.clear();
    for (auto& plane : m_planes) {
      plane.clear();
    }
  }

  std::array<const MapDocument*, TileHelper::gkMaxLayers> m_documents{};
  std::array<std::uint64_t, TileHelper::gkMaxLayers> m_revisions{};
  const MapDocument* m_target{};
  std::uint64_t m_layerRevision{};
  const TilePainter* m_painter{};
  TilePainter::Mode m_mode{};
  std::function<void(const MapDocument::Stroke&, const std::string&, bool)> m_stamp;
  ore::script::PluginUi* m_plugin{};
  size_t m_revision{};
  Tools::Tool m_tool;
  Tools::Stroke m_stroke;
  bool m_exact{};
  bool m_drawing{};
  bool m_hovering{};
  int m_brush{};
  static constexpr std::size_t MAX_WRITES = 1UZ << 20U;
  std::function<std::optional<int>()> m_selectedLayer;
  std::function<void(TilePainter::TileStack&, int)> m_previewBrush;
  std::function<void(const std::string&)> m_applyWrites;
  std::vector<TilePainter::Write> m_writes;
  std::array<MapDocument::Stroke, ::TilePainter::skRegionLayer> m_planes;
  MapDocument::Stroke m_regions;
  MapDocument::Stroke m_pending;
  MapDocument::Stroke m_flushed;
};
} // namespace editor
