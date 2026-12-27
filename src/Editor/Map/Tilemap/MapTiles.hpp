#ifndef ORE_MAP_TILES_HPP
#define ORE_MAP_TILES_HPP

#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/render/Renderer.hpp"
#include <array>
#include <bitset>
#include <span>
#include <vector>

namespace editor {
struct MapTiles {
  [[nodiscard]] static int sheet(int id);
  int tileSize = 48;
  int characterShift{6};
  std::array<glacier::Image, 9> images;
  std::vector<unsigned> flags;
  [[nodiscard]] bool isUpper(int id) const;
  [[nodiscard]] bool isTable(int id) const;
  void paintTableEdge(glacier::render::Renderer&, glacier::Rect, int above, int base, int overlay, float opacity = 1.F) const;
  void paint(glacier::render::Renderer&, glacier::Rect, int tileId, int frame, float glow = 0.F, float opacity = 1.F) const;

  // Four layer-major tile planes, optionally followed by shadows and regions.
  [[nodiscard]] glacier::Image thumbnail(int width, int height, std::span<const int> data, int maxSize = 1024) const;
};

class MapTileCoverage {
public:
  [[nodiscard]] bool update(const MapTiles& tiles);
  [[nodiscard]] int visibleSheet(int id);

private:
  struct Coverage {
    std::bitset<256> known;
    std::bitset<256> visible;
  };

  decltype(MapTiles::images) m_images;
  std::array<Coverage, 5> m_coverage{};
  int m_tileSize{};
};
} // namespace editor

#endif
