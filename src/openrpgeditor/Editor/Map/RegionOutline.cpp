#include "Editor/Map/RegionOutline.hpp"

#include <algorithm>
#include <cstdint>
#include <tuple>
#include <unordered_set>

namespace RegionOutline {
namespace {

std::uint64_t key(const int x, const int y) { return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(y); }

// A unit edge: along a line (a row's top or a column's left), from a cell's position along it
struct Edge {
  int line;
  int at;
  bool operator<(const Edge& other) const { return std::tie(line, at) < std::tie(other.line, other.at); }
  bool operator==(const Edge&) const = default;
};

// Joins unit edges along the same line that meet into one segment each
template <typename Make>
void join(std::vector<Edge>& edges, std::vector<Segment>& segments, const Make& make) {
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  for (std::size_t i = 0; i < edges.size();) {
    std::size_t end = i + 1;
    while (end < edges.size() && edges[end].line == edges[i].line && edges[end].at == edges[end - 1].at + 1) {
      ++end;
    }
    segments.push_back(make(edges[i].line, edges[i].at, edges[end - 1].at + 1));
    i = end;
  }
}

} // namespace

std::vector<Segment> outline(const std::vector<TilePainter::Cell>& cells) {
  std::unordered_set<std::uint64_t> region;
  region.reserve(cells.size() * 2);
  for (const auto& [x, y] : cells) {
    region.insert(key(x, y));
  }
  const auto inside = [&](const int x, const int y) { return region.contains(key(x, y)); };

  // Each cell's sides that face out of the region
  std::vector<Edge> horizontal;
  std::vector<Edge> vertical;
  for (const auto& [x, y] : cells) {
    if (!inside(x, y - 1)) {
      horizontal.push_back({y, x});
    }
    if (!inside(x, y + 1)) {
      horizontal.push_back({y + 1, x});
    }
    if (!inside(x - 1, y)) {
      vertical.push_back({x, y});
    }
    if (!inside(x + 1, y)) {
      vertical.push_back({x + 1, y});
    }
  }

  std::vector<Segment> segments;
  join(horizontal, segments, [](const int line, const int from, const int to) { return Segment{from, line, to, line}; });
  join(vertical, segments, [](const int line, const int from, const int to) { return Segment{line, from, line, to}; });
  return segments;
}

} // namespace RegionOutline
