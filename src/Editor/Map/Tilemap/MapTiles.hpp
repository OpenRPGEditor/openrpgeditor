#pragma once
#include "glacier/Glacier.hpp"

namespace editor {
struct MapTiles {
  [[nodiscard]] static int sheet(int id);
  int tileSize = 48;
  int characterShift{6};
  std::array<glacier::Image, 9> images;
  std::vector<unsigned> flags;
  [[nodiscard]] bool isUpper(int id) const;
  [[nodiscard]] bool isTable(int id) const;
  void paintTableEdge(glacier::render::Renderer&, glacier::Rect, int above, int base, int overlay) const;
  void paint(glacier::render::Renderer&, glacier::Rect, int tileId, int frame, float glow = 0.F, float opacity = 1.F) const;
};
} // namespace editor
