#pragma once

#include "Editor/Map/MapSplit.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <set>
#include <vector>

namespace editor {
class SplitMapController {
public:
  enum class Mode : std::uint8_t {
    Cuts,
    Grid,
    Boxes,
  };

  enum class Action : std::uint8_t {
    Place,
    Remove,
  };

  struct Point {
    int x{}, y{};
  };

  struct Gesture {
    Point start;
    bool vertical{};
    int original{};
    int current{};
  };

  // Bound the number of files staged in one undo transaction.
  static constexpr std::size_t BATCH_SIZE = 256;

  void open(int width, int height) {
    m_width = width;
    m_height = height;
    m_drag.reset();
    m_rectangles.clear();
    resetCuts();
  }

  void resetCuts() {
    m_x = {0, m_width};
    m_y = {0, m_height};

    if (m_width >= m_height) {
      m_x.insert(m_width / 2);
    } else {
      m_y.insert(m_height / 2);
    }
  }

  void clearBoxes() {
    m_rectangles.clear();
  }

  [[nodiscard]] const std::set<int>& cuts(bool vertical) const {
    return vertical ? m_x : m_y;
  }

  [[nodiscard]] const std::optional<Gesture>& gesture() const {
    return m_drag;
  }

  [[nodiscard]] const std::vector<MapSplit::Rect>& pieces() const {
    return m_pieces;
  }

  [[nodiscard]] bool gridChanged(int width, int height) const {
    return m_gridWidth != width || m_gridHeight != height;
  }

  void rebuild(Mode mode, int width, int height) {
    m_mode = mode;
    m_pieces.clear();
    if (mode == Mode::Boxes) {
      m_pieces = m_rectangles;
    } else if (mode == Mode::Grid) {
      m_gridWidth = width;
      m_gridHeight = height;
      if (width < 1 || height < 1) {
        return;
      }

      for (int top = 0; top < m_height && m_pieces.size() <= BATCH_SIZE; top += height) {
        for (int left = 0; left < m_width && m_pieces.size() <= BATCH_SIZE; left += width) {
          m_pieces.push_back({.x = left, .y = top, .width = std::min(width, m_width - left), .height = std::min(height, m_height - top)});
        }
      }
    } else {
      for (auto row = m_y.begin(); row != m_y.end() && std::next(row) != m_y.end() && m_pieces.size() <= BATCH_SIZE; ++row) {
        for (auto column = m_x.begin(); column != m_x.end() && std::next(column) != m_x.end() && m_pieces.size() <= BATCH_SIZE; ++column) {
          m_pieces.push_back({.x = *column, .y = *row, .width = *std::next(column) - *column, .height = *std::next(row) - *row});
        }
      }
    }
  }

  void press(Action action, Point tile, bool vertical, int cut) {
    if (m_mode == Mode::Grid) {
      return;
    }

    if (m_mode == Mode::Boxes) {
      if (action == Action::Remove) {
        std::erase_if(m_rectangles, [tile](const auto& part) {
          return tile.x >= part.x && tile.x < part.x + part.width && tile.y >= part.y && tile.y < part.y + part.height;
        });
      } else if (m_rectangles.size() < BATCH_SIZE) {
        m_drag = Gesture{.start = tile};
        m_rectangles.push_back({.x = tile.x, .y = tile.y, .width = 1, .height = 1});
      }
    } else {
      auto& cuts = vertical ? m_x : m_y;
      if (action == Action::Remove) {
        if (cut != 0) {
          cuts.erase(cut);
        }
      } else {
        if ((vertical ? m_width : m_height) < 2) {
          return;
        }

        const int at = cut != 0 ? cut : std::clamp(vertical ? tile.x : tile.y, 1, (vertical ? m_width : m_height) - 1);
        if (cut == 0 && cuts.size() > BATCH_SIZE) {
          return;
        }

        const bool inserted = cuts.insert(at).second;
        m_drag = Gesture{.start = tile, .vertical = vertical, .original = inserted ? 0 : at, .current = at};
      }
    }
  }

  void drag(Point tile) {
    if (!m_drag) {
      return;
    }

    if (m_mode == Mode::Boxes) {
      tile.x = std::clamp(tile.x, 0, m_width - 1);
      tile.y = std::clamp(tile.y, 0, m_height - 1);
      const auto start = m_drag->start;
      m_rectangles.back() = {.x = std::min(tile.x, start.x), .y = std::min(tile.y, start.y), .width = std::abs(tile.x - start.x) + 1, .height = std::abs(tile.y - start.y) + 1};
    } else {
      auto& cuts = m_drag->vertical ? m_x : m_y;
      const auto current = cuts.find(m_drag->current);
      const int at = std::clamp(m_drag->vertical ? tile.x : tile.y, *std::prev(current) + 1, *std::next(current) - 1);
      if (at == m_drag->current) {
        return;
      }

      cuts.erase(current);
      cuts.insert(at);
      m_drag->current = at;
    }
  }

  void cancelDrag() {
    if (!m_drag) {
      return;
    }

    if (m_mode == Mode::Boxes) {
      m_rectangles.pop_back();
    } else {
      auto& cuts = m_drag->vertical ? m_x : m_y;
      cuts.erase(m_drag->current);
      if (m_drag->original != 0) {
        cuts.insert(m_drag->original);
      }
    }

    m_drag.reset();
  }

  [[nodiscard]] bool finishDrag() {
    if (!m_drag) {
      return false;
    }

    if (m_mode == Mode::Boxes) {
      const auto& box = m_rectangles.back();
      const bool conflict = std::any_of(m_rectangles.begin(), std::prev(m_rectangles.end()), [&box](const auto& other) {
        return box.x < other.x + other.width && other.x < box.x + box.width && box.y < other.y + other.height && other.y < box.y + box.height;
      });
      if (conflict) {
        cancelDrag();
        return false;
      }
    }

    m_drag.reset();
    return true;
  }

private:
  int m_width{}, m_height{};
  int m_gridWidth{}, m_gridHeight{};
  Mode m_mode{Mode::Cuts};
  std::set<int> m_x, m_y;
  std::vector<MapSplit::Rect> m_rectangles, m_pieces;
  std::optional<Gesture> m_drag;
};
} // namespace editor
