#pragma once

#include "glacier/util/Math.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace editor {
class MapDocument {
public:
  int width = 0;
  int height = 0;
  int count = 0;
  enum class Tool {
    Pencil,
    Rectangle,
    Fill,
    Eraser
  };

  using Stroke = std::unordered_map<int, std::uint16_t>;
  using Layer = std::vector<std::uint16_t>;

  [[nodiscard]] const Layer& cells() const {
    return m_cells;
  }

  [[nodiscard]] std::uint64_t revision() const {
    return m_revision;
  }

  [[nodiscard]] bool editing() const {
    return m_anchor >= 0;
  }

  [[nodiscard]] bool canUndo() const {
    return !m_undo.empty();
  }

  [[nodiscard]] bool canRedo() const {
    return !m_redo.empty();
  }

  void checkpoint() {
    m_saved = m_cells;
    m_modified = false;
  }

  [[nodiscard]] bool isModified() const {
    return m_modified;
  }

  void begin(int index, Tool tool, std::uint16_t value) {
    if (index < 0 || index >= count) {
      return;
    }

    cancel();
    m_before = m_cells;
    m_anchor = m_last = index;
    m_tool = tool;

    m_value = tool == Tool::Eraser ? 0 : value;
    if (m_cells.at(index) == m_value) {
      return;
    }

    if (tool == Tool::Fill) {
      fill(index);
    } else {
      m_cells.at(index) = m_value;
    }

    changed();
  }

  void drag(int index) {
    if (!editing() || index < 0 || index >= count || index == m_last || m_tool == Tool::Fill) {
      return;
    }

    if (m_tool == Tool::Rectangle) {
      previewRectangle(index);
      m_last = index;
      return;
    }

    bool painted = false;
    int column = m_last % width;
    int row = m_last / width;
    const int endX = index % width;
    const int endY = index / width;
    // Bresenham's line algorithm covers tiles skipped by fast pointer motion.
    const int dx = glacier::util::abs(endX - column);
    const int dy = -glacier::util::abs(endY - row);
    int error = dx + dy;
    for (;;) {
      painted |= replaceCell((row * width) + column, m_value);
      if (column == endX && row == endY) {
        break;
      }

      const int twice = 2 * error;
      if (twice >= dy) {
        error += dy;
        column += column < endX ? 1 : -1;
      }

      if (twice <= dx) {
        error += dx;
        row += row < endY ? 1 : -1;
      }
    }

    m_last = index;
    if (painted) {
      changed();
    }
  }

  void cancel() {
    if (editing()) {
      if (m_cells != m_before) {
        m_cells = m_before;
        changed();
      }

      m_anchor = -1;
    }
  }

  // Large fills would otherwise allocate one hash node per covered tile.
  bool applyLayer(Layer next, std::string label) {
    if (editing() || next.size() != m_cells.size() || next == m_cells) {
      return false;
    }

    touch();
    m_before = std::move(m_cells);
    m_cells = std::move(next);
    m_modified = m_cells != m_saved;
    record(std::move(label));
    return true;
  }

  void applyStroke(const Stroke& changes, std::string label) {
    if (changes.empty()) {
      return;
    }

    cancel();
    bool painted = false;
    for (const auto& [index, value] : changes) {
      if (index < 0 || index >= count || m_cells.at(index) == value) {
        continue;
      }

      if (!painted) {
        m_before = m_cells;
        painted = true;
      }

      m_cells.at(index) = value;
    }

    if (painted) {
      changed();
      record(std::move(label));
    }
  }

  [[nodiscard]] std::string_view undoText() const {
    return canUndo() ? std::string_view(m_undo.back().label) : std::string_view{};
  }

  [[nodiscard]] std::string_view redoText() const {
    return canRedo() ? std::string_view(m_redo.back().label) : std::string_view{};
  }

  void commit() {
    if (!editing()) {
      return;
    }

    m_anchor = -1;
    record({});
  }

  void undo() {
    restore(m_undo, m_redo);
  }

  void redo() {
    restore(m_redo, m_undo);
  }

  void reset(int w, int h, Layer layer) {
    cancel();
    touch();
    width = w;
    height = h;
    count = w * h;
    m_cells = std::move(layer);
    checkpoint();
    m_undo.clear();
    m_redo.clear();
  }

private:
  // A gesture records one undo step for all affected layers and neighbors.
  friend class TilePainter;

  struct History {
    Layer cells;
    std::string label;
  };

  void record(std::string label) {
    if (m_before == m_cells) {
      return;
    }

    if (m_undo.size() == 128) {
      m_undo.pop_front();
    }

    m_undo.push_back({std::move(m_before), std::move(label)});
    m_redo.clear();
  }

  void restore(std::deque<History>& from, std::deque<History>& to) {
    cancel();
    if (from.empty()) {
      return;
    }

    touch();
    to.push_back({std::move(m_cells), std::move(from.back().label)});
    m_cells = std::move(from.back().cells);
    m_modified = m_cells != m_saved;
    from.pop_back();
  }

  void changed() {
    touch();
    m_modified = m_cells != m_saved;
  }

  bool replaceCell(int index, std::uint16_t value) {
    auto& cell = m_cells.at(index);
    if (cell == value) {
      return false;
    }

    cell = value;
    return true;
  }

  void previewRectangle(int index) {
    const int anchorX = m_anchor % width;
    const int anchorY = m_anchor / width;
    const int left = glacier::util::min(anchorX, index % width);
    const int right = glacier::util::max(anchorX, index % width);
    const int top = glacier::util::min(anchorY, index / width);
    const int bottom = glacier::util::max(anchorY, index / width);
    bool painted = false;

    // Restore only the part of the previous preview outside the new rectangle.
    for (int row = glacier::util::min(anchorY, m_last / width); row <= glacier::util::max(anchorY, m_last / width); ++row) {
      for (int column = glacier::util::min(anchorX, m_last % width); column <= glacier::util::max(anchorX, m_last % width); ++column) {
        if (row < top || row > bottom || column < left || column > right) {
          const int cell = (row * width) + column;
          painted |= replaceCell(cell, m_before.at(cell));
        }
      }
    }

    for (int row = top; row <= bottom; ++row) {
      for (int column = left; column <= right; ++column) {
        painted |= replaceCell((row * width) + column, m_value);
      }
    }

    if (painted) {
      changed();
    }
  }

  void fill(int first) {
    const auto previous = m_cells.at(first);
    std::vector<int> pending{first};
    m_cells[first] = m_value;
    while (!pending.empty()) {
      const int i = pending.back();
      pending.pop_back();
      for (int j : {i - 1, i + 1, i - width, i + width}) {
        if (j < 0 || j >= count || (j / width != i / width && j % width != i % width) || m_cells[j] != previous) {
          continue;
        }

        m_cells[j] = m_value;
        pending.push_back(j);
      }
    }
  }

  // A different map can replace this object, reusing the same layer
  // allocation. A per-instance counter alone cannot identify that change.
  void touch() {
    static std::atomic_uint64_t next{1};
    m_revision = next.fetch_add(1, std::memory_order_relaxed);
  }

  std::uint64_t m_revision{};
  Layer m_cells{};
  Layer m_saved;
  bool m_modified{};
  Layer m_before{};
  std::deque<History> m_undo;
  std::deque<History> m_redo;
  int m_anchor = -1;
  int m_last = 0;
  Tool m_tool = Tool::Pencil;

  std::uint16_t m_value = 0;
};
} // namespace editor
