#pragma once

#include "Editor/Map/MapDocument.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/Glacier.hpp"

#include "Editor/Map/Tilemap/TilePainter.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

namespace editor {
// A plugin can paint during begin and move. Keep all those writes in the
// preview until end succeeds, so cancellation cannot dirty the map.
class PluginBrush {
public:
  using Tools = ore::script::PluginMapTools;
  using Phase = Tools::Phase;

  std::function<void(const MapDocument::Stroke&, const std::string&, bool)> applyTiles;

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
    return m_drawing;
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

    const bool release = event.type == MouseUp && event.button == 1;
    if (index < 0 || index >= layer.count || !layer.width) {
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
    const bool begin = event.type == MouseDown && event.button == 1;
    if (begin) {
      cancel();
    }

    if (!m_drawing) {
      if (!begin && event.type != MouseMove) {
        return true;
      }

      if (!begin && m_hovering && !moved && m_brush == brush && m_stroke.regionMode == regionMode && m_stroke.mapWidth == layer.width && m_stroke.mapHeight == layer.height) {
        return true;
      }

      m_stroke.clearResults();
      m_hovering = !begin;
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
      m_stroke.visitEdits([&](const Tools::Cell& cell, bool removing) {
        if (!valid(cell) || (!removing && !m_stroke.hasSelection)) {
          return;
        }

        const int indexInLayer = (cell.y * layer.width) + cell.x;
        if (removing) {
          m_pending[indexInLayer] = !regionMode && applyTiles ? TilePainter::ERASE : 0;
        } else {
          m_pending[indexInLayer] = static_cast<std::uint16_t>(m_brush);
        }
      });
    }

    if (release) {
      const auto label = m_tool.undoText.empty() ? glacier::tr("Paint Tiles") : m_tool.undoText;
      if (!regionMode && applyTiles) {
        applyTiles(m_pending, label, m_exact);
      } else {
        layer.applyStroke(m_pending, label);
      }

      reset();
    }

    return true;
  }

  template <typename Draw>
  void preview(int brush, Draw draw) const {
    if (!selected() || m_stroke.mapWidth <= 0) {
      return;
    }

    for (const auto& [index, value] : m_pending) {
      draw(index % m_stroke.mapWidth, index / m_stroke.mapWidth, value == TilePainter::ERASE ? 0 : value);
    }

    for (const auto& cell : m_stroke.preview) {
      if (valid(cell)) {
        draw(cell.x, cell.y, m_stroke.paintPreview ? (m_drawing ? m_brush : brush) : -1);
      }
    }
  }

private:
  bool valid(const Tools::Cell& cell) const {
    return cell.x >= 0 && cell.x < m_stroke.mapWidth && cell.y >= 0 && cell.y < m_stroke.mapHeight;
  }

  void reset() {
    m_drawing = false;
    m_hovering = false;
    m_stroke.clearResults();
    m_pending.clear();
  }

  ore::script::PluginUi* m_plugin{};
  size_t m_revision{};
  Tools::Tool m_tool;
  Tools::Stroke m_stroke;
  bool m_exact{};
  bool m_drawing{};
  bool m_hovering{};
  int m_brush{};
  MapDocument::Stroke m_pending;
};
} // namespace editor
