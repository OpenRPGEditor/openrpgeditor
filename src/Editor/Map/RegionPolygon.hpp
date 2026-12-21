#pragma once
#include "Editor/Map/MapDocument.hpp"
#include <span>

namespace editor {
// Coordinates refer to grid corners, with y increasing downwards.
struct RegionPoint {
  int x{}, y{};
  bool operator==(const RegionPoint&) const = default;
};

struct RegionSpan {
  int y{}, first{}, end{};
  bool operator==(const RegionSpan&) const = default;
};

struct RegionRing {
  int id{};
  std::size_t first{}, count{};
  std::int64_t area{};

  [[nodiscard]] bool hole() const {
    return area < 0;
  }
};

class RegionPolygon {
public:
  // Rings are closed implicitly. Positive outer rings and negative holes are
  // stored separately, including when their only contact is a shared vertex.
  bool update(const MapDocument& document);

  [[nodiscard]] std::span<const RegionRing> rings() const {
    return m_rings;
  }

  [[nodiscard]] std::span<const RegionPoint> vertices(const RegionRing& ring) const {
    return std::span(m_vertices).subspan(ring.first, ring.count);
  }

  // Bits 0 through 3 are the top, right, bottom and left outline edges.
  [[nodiscard]] uint8_t edges(int index) const {
    return index >= 0 && size_t(index) < m_edges.size() ? m_edges[index] : 0;
  }

  static std::vector<RegionSpan> rasterize(std::span<const RegionPoint> vertices, int width, int height);
  static bool paint(MapDocument& document, std::span<const RegionPoint> vertices, int brush);

private:
  std::vector<RegionPoint> m_vertices;
  std::vector<RegionRing> m_rings;
  std::vector<uint8_t> m_edges;
  const uint16_t* m_source{};
  uint64_t m_revision{};
  int m_width{}, m_height{};
  void append(int id, std::span<const RegionPoint> path);
};

// A drag keeps a mask of the source component. Querying the translated
// cells is constant time and does not copy the map on pointer motion.
class RegionTranslation {
public:
  bool begin(const MapDocument& document, int index);
  void translate(int dx, int dy);
  // Intersect the flood-filled island with an inclusive selection in tile coordinates.
  bool restrictTo(RegionPoint first, RegionPoint last);
  [[nodiscard]] bool matches(const MapDocument& document) const;
  [[nodiscard]] bool covers(int x, int y) const;
  [[nodiscard]] int at(const MapDocument& document, int x, int y) const;

  [[nodiscard]] RegionPoint offset() const {
    return m_offset;
  }

  bool commit(MapDocument& document) const;

private:
  const uint16_t* m_source{};
  uint64_t m_revision{};
  int m_width{}, m_height{}, m_id{};
  RegionPoint m_low{}, m_high{}, m_offset{};
  std::vector<uint8_t> m_mask;
  std::vector<int> m_cells;
};

// Corner drags affect the two incident edges. An edge pip moves both
// endpoints along its normal. All preview state stays outside the document.
class RegionReshape {
public:
  bool begin(const MapDocument& map, const RegionPolygon& polygons, const RegionRing& ring, size_t point, bool edge);
  void translate(int dx, int dy);

  [[nodiscard]] bool matches(const MapDocument& map) const {
    return m_island.matches(map);
  }

  [[nodiscard]] int at(const MapDocument& map, int x, int y) const;

  [[nodiscard]] std::span<const RegionPoint> vertices() const {
    return m_vertices;
  }

  [[nodiscard]] bool covers(int x, int y) const;
  bool commit(MapDocument& map) const;

private:
  void mark(std::span<const RegionSpan> spans, int value);
  RegionTranslation m_island;
  std::vector<RegionPoint> m_vertices;
  std::vector<RegionSpan> m_preview;
  std::vector<int8_t> m_changes;
  RegionPoint m_start{}, m_end{}, m_offset{};
  size_t m_first{}, m_last{};
  int m_id{}, m_width{}, m_height{}, m_sign{};
};
} // namespace editor
