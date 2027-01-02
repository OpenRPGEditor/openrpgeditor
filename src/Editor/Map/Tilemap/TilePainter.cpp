#include "Editor/Map/Tilemap/TilePainter.hpp"
#include "Database/AutotileUpdater.hpp"
#include "Database/MapData.hpp"
#include "Database/TileHelper.hpp"
#include "Database/TilePainter.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "glacier/core/Translation.hpp"
#include <cstdint>

#include <algorithm>
#include <array>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Mode = TilePainter::Mode;
using Tool = MapDocument::Tool;
using glacier::tr;
constexpr std::size_t MAX_HISTORY_CELLS = 1U << 20U;
constexpr std::size_t MAX_GESTURES = 128;
constexpr unsigned VISITED = 0x10;
constexpr unsigned CAST_SHADOW = 0x20;
constexpr unsigned PENDING = 0x40;
constexpr unsigned UPDATE_MASK = 0x0f;

int plane(Mode mode) {
  return magic_enum::enum_integer(mode) - magic_enum::enum_integer(Mode::Layer1);
}

bool validTile(int tile) {
  return tile >= 0 && tile < TileHelper::TILE_ID_MAX;
}

std::string toolName(Tool tool) {
  switch (tool) {
  case Tool::Pencil:
    return tr("Paint Tiles");
  case Tool::Rectangle:
    return tr("Rectangle");
  case Tool::Fill:
    return tr("Fill");
  case Tool::Eraser:
    return tr("Erase Tiles");
  }

  return {};
}
} // namespace

TilePainter::TilePainter(std::array<MapDocument, 5>& layers)
: m_layers(layers) {
  reset();
}

void TilePainter::reset() {
  if (m_anchor >= 0) {
    restorePreview();
    publish();
  }

  m_anchor = -1;
  m_preview = {};
  m_undo.clear();
  m_redo.clear();
  m_updates.clear();
  m_changed = 0;
  m_sampled = false;
  m_width = m_layers.get().at(0).width;
  m_height = m_layers.get().at(0).height;
  m_count = rpgm::mapData::validDimensions(m_width, m_height) ? m_width * m_height : 0;
  for (std::size_t layerIndex = 0; layerIndex < m_layers.get().size(); ++layerIndex) {
    const auto& layer = m_layers.get().at(layerIndex);
    m_revisions.at(layerIndex) = layer.revision();
    if (layer.width != m_width || layer.height != m_height || layer.count != m_count || layer.cells().size() != static_cast<std::size_t>(m_count)) {
      m_count = 0;
    }
  }

  m_slots.assign(static_cast<std::size_t>(m_count) * 5, -1);
  m_marks.assign(m_count, 0);
}

bool TilePainter::current() const {
  for (std::size_t layerIndex = 0; layerIndex < m_layers.get().size(); ++layerIndex) {
    if (m_layers.get().at(layerIndex).revision() != m_revisions.at(layerIndex)) {
      return false;
    }
  }

  return true;
}

bool TilePainter::ready() {
  // MapTreeDocument may replace the whole array at the same address.
  if (!current()) {
    reset();
  }

  return m_count > 0 && std::ranges::none_of(m_layers.get(), &MapDocument::editing);
}

void TilePainter::setMode(Mode mode) {
  if (mode != m_mode && mode <= Mode::Layer4) {
    cancel();
    m_mode = mode;
  }
}

std::optional<int> TilePainter::selectedLayer() const {
  return m_mode == Mode::Automatic ? std::nullopt : std::optional{plane(m_mode)};
}

void TilePainter::setWorld(bool world) {
  if (m_world != world) {
    cancel();
    m_world = world;
  }
}

void TilePainter::setBrush(int tile) {
  if (m_sampled || m_brush != tile) {
    cancel();
  }

  m_sampled = false;
  m_brush = validTile(tile) ? tile : -1;
}

int TilePainter::sample(int index) {
  if (!ready() || index < 0 || index >= m_count) {
    return -1;
  }

  cancel();
  m_sample.fill(0);
  if (m_mode == Mode::Automatic) {
    for (int layerIndex = 0; layerIndex < ::TilePainter::skShadowLayer; ++layerIndex) {
      m_sample.at(layerIndex) = m_layers.get().at(layerIndex).cells().at(index);
    }

    m_brush = m_sample.at(1) != 0 ? m_sample.at(1) : m_sample.at(0);
  } else {
    const int layerIndex = plane(m_mode);
    m_brush = m_sample.at(layerIndex) = m_layers.get().at(layerIndex).cells().at(index);
  }

  m_sampled = true;
  m_sampleMode = m_mode;
  return m_brush;
}

void TilePainter::write(int layer, int index, int tile) {
  auto& cell = m_layers.get().at(layer).m_cells.at(index);
  if (std::cmp_equal(cell, tile)) {
    return;
  }

  const int key = (layer * m_count) + index;
  int& slot = m_slots.at(key);
  if (slot < 0) {
    slot = static_cast<int>(m_preview.changes.size());
    m_preview.changes.push_back({.key = key, .before = cell, .after = cell});
  }

  m_preview.changes.at(slot).after = cell = static_cast<std::uint16_t>(tile);
  m_changed |= 1U << static_cast<unsigned>(layer);
}

void TilePainter::publish() {
  // MapState checkpoints the actual layers on save, even when history is
  // retained. Compare against those saved cells on previews and restores too.
  for (std::size_t layerIndex = 0; layerIndex < m_layers.get().size(); ++layerIndex) {
    if ((m_changed & (1U << static_cast<unsigned>(layerIndex))) == 0) {
      continue;
    }

    auto& layer = m_layers.get().at(layerIndex);
    layer.m_modified = layer.m_cells != layer.m_saved;
    layer.touch();
    m_revisions.at(layerIndex) = layer.revision();
  }

  m_changed = 0;
}

void TilePainter::restorePreview() {
  for (const auto& change : m_preview.changes) {
    const int layer = change.key / m_count;
    m_slots.at(change.key) = -1;
    // An external change can replace just one plane during a live preview.
    // Roll back only the planes that still contain our own edits.
    if (m_layers.get().at(layer).revision() != m_revisions.at(layer)) {
      continue;
    }

    m_layers.get().at(layer).m_cells.at(change.key % m_count) = change.before;
    m_changed |= 1U << static_cast<unsigned>(layer);
  }

  m_preview.changes.clear();
}

bool TilePainter::editing() const {
  return m_anchor >= 0 && current();
}

bool TilePainter::isModified() const {
  return std::ranges::any_of(m_layers.get(), &MapDocument::isModified);
}

bool TilePainter::canUndo() const {
  return paired(m_undo, false);
}

bool TilePainter::canRedo() const {
  return paired(m_redo, true);
}

std::string_view TilePainter::undoText() const {
  return canUndo() ? std::string_view(m_undo.back().label) : std::string_view{};
}

std::string_view TilePainter::redoText() const {
  return canRedo() ? std::string_view(m_redo.back().label) : std::string_view{};
}

bool TilePainter::cancel() {
  if (!current()) {
    reset();
    return false;
  }

  if (m_anchor < 0) {
    return false;
  }

  restorePreview();
  publish();
  m_anchor = -1;
  return true;
}

bool TilePainter::commit() {
  if (!current()) {
    reset();
    return false;
  }

  if (m_anchor < 0) {
    return false;
  }

  m_anchor = -1;
  for (const auto& change : m_preview.changes) {
    m_slots.at(change.key) = -1;
  }

  std::erase_if(m_preview.changes, [](const Change& change) {
    return change.before == change.after;
  });
  if (m_preview.changes.empty() && m_preview.link == 0) {
    return false;
  }

  m_redo.clear();
  m_undo.push_back(std::move(m_preview));
  m_preview = {};
  // Bound both the number of gestures and the memory consumed by large fills.
  std::size_t entries = 0;
  for (const auto& gesture : m_undo) {
    entries += gesture.changes.capacity();
  }

  while (m_undo.size() > MAX_GESTURES || (m_undo.size() > 1 && entries > MAX_HISTORY_CELLS)) {
    entries -= m_undo.front().changes.capacity();
    m_undo.pop_front();
  }

  return true;
}

bool TilePainter::restore(History& from, History& to, bool forward) {
  cancel();
  if (!ready() || !paired(from, forward)) {
    return false;
  }

  if (const auto link = from.back().link; link != 0) {
    if (forward) {
      m_regions->restore(m_regions->m_redo, m_regions->m_undo, link);
    } else {
      m_regions->restore(m_regions->m_undo, m_regions->m_redo, link);
    }
  }

  for (const auto& change : from.back().changes) {
    const int layer = change.key / m_count;
    m_layers.get().at(layer).m_cells.at(change.key % m_count) = forward ? change.after : change.before;
    m_changed |= 1U << static_cast<unsigned>(layer);
  }

  publish();
  to.push_back(std::move(from.back()));
  from.pop_back();
  return true;
}

bool TilePainter::undo() {
  return restore(m_undo, m_redo, false);
}

bool TilePainter::redo() {
  return restore(m_redo, m_undo, true);
}

void TilePainter::checkpoint() {
  if (!ready()) {
    return;
  }

  commit();
  for (auto& layer : m_layers.get()) {
    layer.checkpoint();
  }
}

void TilePainter::paint(int index, int tile, bool erase, std::optional<int> layer) {
  const bool sampled = !layer && m_sampled && tile == m_brush && !erase;
  const auto set = [&](int layerIndex, int value) {
    const int old = m_layers.get().at(layerIndex).cells().at(index);
    write(layerIndex, index, value);
    const bool ground = layerIndex == 0 && !layer && m_mode == Mode::Automatic && !sampled;
    const bool reshape = TileHelper::isAutoTile(old) || TileHelper::isAutoTile(value);
    if (m_exact || (!reshape && (!ground || old == value))) {
      return;
    }

    if ((m_marks.at(index) & UPDATE_MASK) == 0) {
      m_updates.push_back(index);
      m_marks.at(index) |= PENDING;
    }

    m_marks.at(index) |= 1U << static_cast<unsigned>(layerIndex);
    if (ground) {
      m_marks.at(index) |= CAST_SHADOW;
    }
  };

  if (layer) {
    set(*layer, tile);
    return;
  }

  const auto read = [&](int layerIndex) {
    return m_layers.get().at(layerIndex).cells().at(index);
  };
  placeBrush(tile, erase, sampled, read, set);
}

void TilePainter::previewBrush(TileStack& tiles, int tile) const {
  const auto read = [&](int layerIndex) {
    return tiles.at(layerIndex);
  };
  const auto set = [&](int layerIndex, int value) {
    tiles.at(layerIndex) = value;
  };
  const bool erase = std::cmp_equal(tile, ERASE);
  if (erase || validTile(tile)) {
    placeBrush(tile, erase, m_sampled && tile == m_brush && !erase, read, set);
  }
}

void TilePainter::placeBrush(int tile, bool erase, bool sampled, const auto& read, const auto& set) const {
  if (m_mode != Mode::Automatic) {
    set(plane(m_mode), erase ? 0 : tile);
    return;
  }

  if (erase) {
    // Peel just the highest occupied plane. A pointer crossing its own
    // stroke must not accidentally erase the tile underneath.
    for (int layerIndex = ::TilePainter::skShadowLayer - 1; layerIndex >= 0; --layerIndex) {
      if (read(layerIndex) != 0) {
        set(layerIndex, 0);
        break;
      }
    }

    return;
  }

  if (sampled) {
    if (m_sampleMode == Mode::Automatic) {
      for (int layerIndex = 0; layerIndex < ::TilePainter::skShadowLayer; ++layerIndex) {
        set(layerIndex, m_sample.at(layerIndex));
      }
    } else {
      set(plane(m_sampleMode), tile);
    }

    return;
  }

  if (tile < TileHelper::TILE_ID_A5) {
    const int upper = read(3);
    if (tile == 0 || upper != tile) {
      set(2, tile != 0 ? upper : 0);
      set(3, tile);
    }

    return;
  }

  // A1's first water overlays are paired with the first water tile. In a
  // world tileset A2 columns 1 and 3 are paired with their left neighbors.
  const int kind = TileHelper::getAutoTileKind(tile);
  const int column = kind % 8;
  if (TileHelper::isTileA1(tile) && kind >= 1 && kind <= 3) {
    set(0, TileHelper::TILE_ID_A1);
    set(1, tile);
  } else if (TileHelper::isTileA2(tile) && column >= 4) {
    set(1, tile);
  } else if (m_world && TileHelper::isTileA2(tile) && (column == 1 || column == 3)) {
    set(0, tile - 48);
    set(1, tile);
  } else {
    set(0, tile);
    set(1, 0);
  }

  set(2, 0);
  set(3, 0);
}

void TilePainter::reshape() {
  if (m_updates.empty()) {
    return;
  }

  bool castShadow = false;
  AutotileUpdater updater(
      m_width, m_height,
      [&](int tileX, int tileY, int layerIndex) {
        return m_layers.get().at(layerIndex).cells().at((tileY * m_width) + tileX);
      },
      [&](int tileX, int tileY, int layerIndex, int tile) {
        if (layerIndex != ::TilePainter::skShadowLayer || castShadow) {
          write(layerIndex, (tileY * m_width) + tileX, tile);
        }
      });

  // Only the current batch needs its pre-edit tiles. Earlier parts of a
  // pencil stroke are already joined and become the baseline for this drag.
  const AutotileUpdater::Read before = [&](int tileX, int tileY, int layerIndex) {
    const int index = (tileY * m_width) + tileX;
    const int slot = (m_marks.at(index) & PENDING) != 0 ? m_slots.at((layerIndex * m_count) + index) : -1;
    return slot < 0 ? m_layers.get().at(layerIndex).cells().at(index) : m_preview.changes.at(slot).before;
  };

  // All raw writes are visible before joining tiles. Coalesce dense areas
  // without enclosing holes in fills and sparse plugin stamps.
  for (const int index : m_updates) {
    const int tileY = index / m_width;
    for (int layerIndex = 0; layerIndex < ::TilePainter::skShadowLayer; ++layerIndex) {
      const unsigned mask = 1U << static_cast<unsigned>(layerIndex);
      if ((m_marks.at(index) & mask) == 0) {
        continue;
      }

      const unsigned flags = mask | (layerIndex == 0 ? CAST_SHADOW : 0U);
      const unsigned span = m_marks.at(index) & flags;
      castShadow = (span & CAST_SHADOW) != 0;
      int left = index;
      int right = index;
      while (left > tileY * m_width && (m_marks.at(left - 1) & flags) == span) {
        --left;
      }

      while (right + 1 < (tileY + 1) * m_width && (m_marks.at(right + 1) & flags) == span) {
        ++right;
      }

      const auto covers = [&](int row) {
        const int offset = (row - tileY) * m_width;
        return std::all_of(m_marks.begin() + (left + offset), m_marks.begin() + (right + offset + 1), [&](unsigned mark) {
          return (mark & flags) == span;
        });
      };

      int top = tileY;
      int bottom = tileY;
      while (top > 0 && covers(top - 1)) {
        --top;
      }

      while (bottom + 1 < m_height && covers(bottom + 1)) {
        ++bottom;
      }

      for (int row = top; row <= bottom; ++row) {
        for (int i = left; i <= right; ++i) {
          m_marks.at(i + ((row - tileY) * m_width)) &= ~flags;
        }
      }

      if (left == right && top == bottom) {
        updater.updateAround(index % m_width, tileY, layerIndex, before);
      } else {
        updater.updateInRect(left % m_width, top, right - left + 1, bottom - top + 1, layerIndex, before);
      }
    }
  }

  for (const int index : m_updates) {
    m_marks.at(index) &= ~PENDING;
  }

  m_updates.clear();
}

void TilePainter::fill(int first) {
  const ::TilePainter::Grid grid{
      .width = m_width,
      .height = m_height,
      .read =
          [&](int column, int row, int layer) {
            return m_layers.get().at(layer).cells().at((row * m_width) + column);
          },
  };
  const auto selected = m_mode == Mode::Automatic ? std::nullopt : std::optional{plane(m_mode)};
  const auto cells = grid.floodCells(first % m_width, first / m_width, selected);
  m_preview.changes.reserve(cells.size());

  // A manual fill selects one tile kind. Ordinary tiles never need neighbor updates.
  if (selected && !TileHelper::isAutoTile(m_brush) && !TileHelper::isAutoTile(m_layers.get().at(*selected).cells().at(first))) {
    for (const auto& [column, row] : cells) {
      write(*selected, (row * m_width) + column, m_brush);
    }

    return;
  }

  for (const auto& [column, row] : cells) {
    paint((row * m_width) + column, m_brush, false);
  }
}

void TilePainter::rectangle(int last) {
  restorePreview();
  const int x0 = m_anchor % m_width;
  const int y0 = m_anchor / m_width;
  const int x1 = last % m_width;
  const int y1 = last / m_width;
  for (int tileY = std::min(y0, y1); tileY <= std::max(y0, y1); ++tileY) {
    for (int tileX = std::min(x0, x1); tileX <= std::max(x0, x1); ++tileX) {
      paint((tileY * m_width) + tileX, m_brush, false);
    }
  }
}

void TilePainter::line(int last) {
  const int width = m_shadow ? 2 * m_width : m_width;
  const bool erase = m_tool == Tool::Eraser;
  for (auto [tileX, tileY] : ::TilePainter::lineCells(m_last % width, m_last / width, last % width, last / width)) {
    if (m_shadow) {
      const int index = ((tileY / 2) * m_width) + (tileX / 2);
      const unsigned bit = 1U << static_cast<unsigned>((2 * (tileY % 2)) + (tileX % 2));
      const unsigned old = m_layers.get().at(::TilePainter::skShadowLayer).cells().at(index);
      write(::TilePainter::skShadowLayer, index, static_cast<int>(erase ? old & ~bit : old | bit));
    } else {
      const int index = (tileY * m_width) + tileX;
      if ((m_marks.at(index) & VISITED) != 0) {
        continue;
      }

      m_marks.at(index) |= VISITED;
      paint(index, m_brush, erase);
    }
  }
}

bool TilePainter::begin(int index, Tool tool, bool exact) {
  if (!ready() || index < 0 || index >= m_count || (tool != Tool::Eraser && !validTile(m_brush))) {
    return false;
  }

  cancel();
  m_anchor = m_last = index;
  m_tool = tool;
  m_exact = exact;
  m_shadow = false;
  m_preview.label = toolName(tool);
  std::ranges::fill(m_marks, 0);
  if (tool == Tool::Fill) {
    fill(index);
  } else if (tool == Tool::Rectangle) {
    rectangle(index);
  } else {
    line(index);
  }

  reshape();
  publish();
  return true;
}

bool TilePainter::drag(int index) {
  if (!editing() || m_shadow || m_tool == Tool::Fill || index < 0 || index >= m_count || index == m_last) {
    return false;
  }

  if (m_tool == Tool::Rectangle) {
    rectangle(index);
  } else {
    line(index);
  }

  m_last = index;
  reshape();
  publish();
  return true;
}

bool TilePainter::validQuarter(int tileX, int tileY) const {
  return tileX >= 0 && tileY >= 0 && tileX < 2 * m_width && tileY < 2 * m_height;
}

bool TilePainter::beginShadow(int quarterX, int quarterY, bool erase) {
  if (!ready() || !validQuarter(quarterX, quarterY)) {
    return false;
  }

  cancel();
  m_anchor = m_last = (quarterY * (2 * m_width)) + quarterX;
  m_shadow = true;
  m_tool = erase ? Tool::Eraser : Tool::Pencil;
  m_preview.label = tr("Shadow Pen");
  line(m_last);
  publish();
  return true;
}

bool TilePainter::dragShadow(int quarterX, int quarterY) {
  if (!editing() || !m_shadow || !validQuarter(quarterX, quarterY)) {
    return false;
  }

  const int index = (quarterY * (2 * m_width)) + quarterX;
  if (index == m_last) {
    return false;
  }

  line(index);
  m_last = index;
  publish();
  return true;
}

void TilePainter::bindRegions(MapDocument& regions) {
  m_regions = &regions;
}

// A mixed stroke is a barrier in both independent histories. Never restore
// half a stroke over later work on the other side.
bool TilePainter::paired(const History& history, bool forward) const {
  if (history.empty() || !current()) {
    return false;
  }

  const auto link = history.back().link;
  if (link == 0) {
    return true;
  }

  if (m_regions == nullptr || m_regions->editing()) {
    return false;
  }

  const auto& regions = forward ? m_regions->m_redo : m_regions->m_undo;
  return !regions.empty() && link == regions.back().link;
}

bool TilePainter::canRestoreRegion(bool forward) const {
  if (m_regions == nullptr || m_regions->editing()) {
    return false;
  }

  const auto& regions = forward ? m_regions->m_redo : m_regions->m_undo;
  if (regions.empty()) {
    return false;
  }

  const auto& tiles = forward ? m_redo : m_undo;
  return regions.back().link == 0 || (!tiles.empty() && tiles.back().link == regions.back().link && current());
}

void TilePainter::restoreRegion(bool forward) {
  if (!canRestoreRegion(forward)) {
    return;
  }

  const auto& regions = forward ? m_regions->m_redo : m_regions->m_undo;
  if (regions.back().link != 0) {
    if (forward) {
      redo();
    } else {
      undo();
    }
  } else if (forward) {
    m_regions->redo();
  } else {
    m_regions->undo();
  }
}

bool TilePainter::applyWrites(const std::vector<Write>& writes, const MapDocument::Stroke& regions, std::string label, bool exact, bool regionMode) {
  if (!ready() || editing() || m_regions == nullptr || m_regions->editing() || m_regions->width != m_width || m_regions->height != m_height) {
    return false;
  }

  m_anchor = 0;
  m_exact = exact;
  m_shadow = false;
  m_preview.label = label;
  for (const auto& edit : writes) {
    const auto index = edit.index;
    const auto layer = edit.layer;
    const auto value = edit.value;
    if (index < 0 || index >= m_count) {
      continue;
    }

    if (layer && *layer >= 0 && *layer < ::TilePainter::skShadowLayer && validTile(value)) {
      paint(index, value, false, layer);
    } else if (!layer && (validTile(value) || std::cmp_equal(value, ERASE))) {
      paint(index, value, std::cmp_equal(value, ERASE));
    }
  }

  reshape();
  // Cast wall shadows first. An explicit quarter wins without disturbing the
  // generated shadow on other quarters or the map's upper flag bits.
  for (const auto& edit : writes) {
    if (edit.layer != ::TilePainter::skShadowLayer || edit.index < 0 || edit.index >= m_count || !std::in_range<std::uint16_t>(edit.value)) {
      continue;
    }

    const auto bits = static_cast<unsigned>(m_layers.get().at(::TilePainter::skShadowLayer).cells().at(edit.index));
    const auto mask = edit.shadowMask;
    write(::TilePainter::skShadowLayer, edit.index, static_cast<int>((bits & ~mask) | (static_cast<unsigned>(edit.value) & mask)));
  }

  publish();
  const bool tilesChanged = std::ranges::any_of(m_preview.changes, [](const Change& change) {
    return change.before != change.after;
  });
  const bool regionChanged = std::ranges::any_of(regions, [&](const auto& entry) {
    return entry.first >= 0 && entry.first < m_count && m_regions->cells().at(entry.first) != entry.second;
  });

  if (regionMode ? tilesChanged : regionChanged) {
    m_regions->applyStroke(regions, std::move(label), true);
    m_preview.link = m_regions->revision();
  } else if (regionChanged) {
    m_regions->applyStroke(regions, std::move(label));
  }

  return commit() || regionChanged;
}

bool TilePainter::stamp(const MapDocument::Stroke& cells, std::string label, bool exact) {
  if (cells.empty() || !ready()) {
    return false;
  }

  cancel();
  m_anchor = 0;
  m_exact = exact;
  m_shadow = false;
  m_preview.label = std::move(label);
  for (const auto& [index, tile] : cells) {
    if (index < 0 || index >= m_count || (!validTile(tile) && tile != ERASE)) {
      continue;
    }

    // Legacy strokes use zero for erase. The explicit sentinel also allows
    // a brush to draw B0 and erase in the same gesture.
    paint(index, tile, tile == ERASE || (tile == 0 && m_brush != 0));
  }

  reshape();
  publish();
  return commit();
}
} // namespace editor
