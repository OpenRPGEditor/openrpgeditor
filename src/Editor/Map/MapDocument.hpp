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
    if (tool == Tool::Fill) {
      touch();
      fill(index);
      m_modified = m_cells != m_saved;
    } else {
      drag(index);
    }
  }

  void drag(int index) {
    if (!editing() || index < 0 || index >= count || m_tool == Tool::Fill) {
      return;
    }

    touch();
    int x = m_last % width;
    int y = m_last / width;
    const int endX = index % width;
    const int endY = index / width;
    if (m_tool == Tool::Rectangle) {
      m_cells = m_before;
      for (int j = glacier::util::min(y, endY); j <= glacier::util::max(y, endY); ++j) {
        for (int i = glacier::util::min(x, endX); i <= glacier::util::max(x, endX); ++i) {
          m_cells[j * width + i] = m_value;
        }
      }

      m_modified = m_cells != m_saved;
      return;
    }

    // Bresenham's line algorithm covers tiles skipped by fast pointer motion.
    const int dx = glacier::util::abs(endX - x);
    const int dy = -glacier::util::abs(endY - y);
    int error = dx + dy;
    for (;;) {
      m_cells[y * width + x] = m_value;
      if (x == endX && y == endY) {
        break;
      }

      const int twice = 2 * error;
      if (twice >= dy) {
        error += dy;
        x += x < endX ? 1 : -1;
      }

      if (twice <= dx) {
        error += dx;
        y += y < endY ? 1 : -1;
      }
    }

    m_last = index;
    m_modified = m_cells != m_saved;
  }

  void cancel() {
    if (editing()) {
      touch();
      m_cells = m_before;
      m_modified = m_cells != m_saved;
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
    m_before = m_cells;
    touch();
    for (const auto& [index, value] : changes) {
      if (index >= 0 && index < count) {
        m_cells[index] = value;
      }
    }

    m_modified = m_cells != m_saved;
    record(std::move(label));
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

  void fill(int first) {
    const auto previous = m_cells[first];
    if (previous == m_value) {
      return;
    }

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
