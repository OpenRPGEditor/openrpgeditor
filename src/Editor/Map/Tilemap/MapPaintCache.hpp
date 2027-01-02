#pragma once
#include "Editor/Map/Tilemap/MapTiles.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <span>
#include <tuple>
#include <vector>

namespace editor {

class EventPaintOrder {
public:
  using Key = std::tuple<int, float, bool, int>;

  std::span<const int> update(std::size_t count, const auto& keyFor) {
    bool changed = count != m_order.size();
    if (changed) {
      m_keys.resize(count);
      m_order.resize(count);
      std::ranges::iota(m_order, 0);
    }

    for (std::size_t row = 0; row < count; ++row) {
      const Key key = keyFor(row);
      auto& previous = m_keys.at(row);
      if (previous != key) {
        previous = key;
        changed = true;
      }
    }

    if (changed) {
      std::ranges::sort(m_order, {}, [this](int row) -> const Key& {
        return m_keys.at(static_cast<std::size_t>(row));
      });
    }

    return m_order;
  }

private:
  std::vector<Key> m_keys;
  std::vector<int> m_order;
};

class TileSources {
public:
  using Patches = std::array<std::array<int, 2>, 4>;

  struct Source {
    glacier::Rect region{};
    const Patches* patches{};
    int left{};
    int top{};
    int sheet{-1};
    int frame{};
  };

  void clear() {
    m_sources.clear();
  }

  [[nodiscard]] const Source* resolve(const MapTiles& tiles, int id, int frame);
  void paint(glacier::render::Renderer& renderer, const MapTiles& tiles, glacier::Rect bounds, int id, int frame, float opacity);

private:
  std::vector<Source> m_sources;
};

} // namespace editor
