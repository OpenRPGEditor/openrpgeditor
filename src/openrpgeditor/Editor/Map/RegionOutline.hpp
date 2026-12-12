#pragma once

#include "Database/TilePainter.hpp"

#include <vector>

/**
 * The outline of a region of cells, any shape: the edges between its cells and those outside it, joined into as few
 * straight lines as they make. Holes in the region are outlined too.
 */
namespace RegionOutline {

// A horizontal or vertical line along cells' edges, in cells: from (x0, y0) to (x1, y1)
struct Segment {
  int x0;
  int y0;
  int x1;
  int y1;
  bool operator==(const Segment&) const = default;
};

std::vector<Segment> outline(const std::vector<TilePainter::Cell>& cells);

} // namespace RegionOutline
