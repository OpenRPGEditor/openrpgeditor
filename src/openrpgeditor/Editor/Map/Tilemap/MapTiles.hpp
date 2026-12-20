#pragma once
#include "glacier/Glacier.hpp"

namespace editor {
struct MapTiles {
  int tileSize = 48;
  std::array<glacier::Image, 9> images;
  void paint(glacier::render::Renderer&, glacier::Rect, int tileId, int frame) const;
};
} // namespace editor
