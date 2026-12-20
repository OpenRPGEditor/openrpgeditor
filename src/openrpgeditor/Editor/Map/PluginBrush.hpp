#pragma once

#include "Editor/Map/MapDocument.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/Glacier.hpp"

#include <unordered_map>

namespace editor {
// A plugin can paint during begin and move. Keep all those writes in the
// preview until end succeeds, so cancellation cannot dirty the map.
class PluginBrush {
public:
  using Tools = ore::script::PluginMapTools;
  using Phase = Tools::Phase;

  void select(ore::script::PluginUi* plugin = nullptr, Tools::Tool tool = {}) {
    cancel();
    m_plugin = plugin;
    m_tool = std::move(tool);
    m_revision = plugin ? plugin->revision() : 0;
  }

  bool belongsTo(const ore::script::PluginUi& plugin) const { return m_plugin == &plugin; }
  bool selected() const { return m_plugin && m_plugin->revision() == m_revision; }
  bool drawing() const { return m_drawing; }

  void cancel() {
    if (m_drawing && selected())
      m_plugin->stroke(m_tool.id, Phase::Cancel, m_stroke);
    reset();
  }

  bool handle(const glacier::render::InputEvent& event, int index, MapDocument& layer, int brush, bool regionMode) {
    using enum glacier::render::InputEventType;
    if (!selected())
      return false;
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
      if (release || !m_drawing)
        cancel();
      return true;
    }
    const int x = index % layer.width;
    const int y = index / layer.width;
    const bool begin = event.type == MouseDown && event.button == 1;
    if (begin)
      cancel();
    if (!m_drawing) {
      if (!begin && event.type != MouseMove)
        return true;
      m_stroke.startX = m_stroke.x = x;
      m_stroke.startY = m_stroke.y = y;
      m_stroke.mapWidth = layer.width;
      m_stroke.mapHeight = layer.height;
      m_stroke.hasSelection = brush >= 0;
      if (m_tool.needsSelection && !m_stroke.hasSelection)
        return true;
      m_stroke.regionMode = regionMode;
      m_stroke.region = regionMode ? brush : 0;
      m_drawing = begin;
    } else if (!release && (event.type != MouseMove || (m_stroke.x == x && m_stroke.y == y)))
      return true;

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
      for (const auto& cell : m_stroke.paint)
        if (valid(cell))
          m_pending[cell.y * layer.width + cell.x] = brush;
      for (const auto& cell : m_stroke.erase)
        if (valid(cell))
          m_pending[cell.y * layer.width + cell.x] = 0;
    }
    if (release) {
      layer.applyStroke(m_pending, m_tool.undoText);
      reset();
    }
    return true;
  }

  template <typename Draw>
  void preview(int brush, Draw draw) const {
    if (!selected() || m_stroke.mapWidth <= 0)
      return;
    for (const auto& [index, value] : m_pending)
      draw(index % m_stroke.mapWidth, index / m_stroke.mapWidth, value);
    for (const auto& cell : m_stroke.preview)
      if (valid(cell))
        draw(cell.x, cell.y, m_stroke.paintPreview ? brush : -1);
  }

private:
  bool valid(const Tools::Cell& cell) const { return cell.x >= 0 && cell.x < m_stroke.mapWidth && cell.y >= 0 && cell.y < m_stroke.mapHeight; }

  void reset() {
    m_drawing = false;
    m_stroke.clearResults();
    m_pending.clear();
  }

  ore::script::PluginUi* m_plugin{};
  size_t m_revision{};
  Tools::Tool m_tool;
  Tools::Stroke m_stroke;
  bool m_drawing{};
  MapDocument::Stroke m_pending;
};
} // namespace editor
