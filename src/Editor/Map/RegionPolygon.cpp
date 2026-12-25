#include "Editor/Map/RegionPolygon.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cmath>

namespace editor {
namespace {
constexpr std::array<RegionPoint, 4> steps{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
constexpr std::array<RegionPoint, 4> corner{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};

bool valid(const MapDocument& map) {
  return map.width > 0 && map.height > 0 && int64_t(map.width) * map.height == map.count && map.cells().size() == size_t(map.count);
}
} // namespace

void RegionPolygon::append(int id, std::span<const RegionPoint> path) {
  if (path.size() < 4) {
    return;
  }

  RegionRing ring{.id = id, .first = m_vertices.size()};
  auto prev = path.back();
  for (size_t i = 0; i < path.size(); ++i) {
    auto p = path[i], next = path[(i + 1) % path.size()];
    if ((prev.x == p.x) != (p.x == next.x)) {
      m_vertices.push_back(p);
    }

    ring.area += int64_t(p.x) * (next.y - p.y);
    prev = p;
  }

  ring.count = m_vertices.size() - ring.first;
  m_rings.push_back(ring);
}

bool RegionPolygon::update(const MapDocument& map) {
  if (m_source == map.cells().data() && m_revision == map.revision() && m_width == map.width && m_height == map.height) {
    return false;
  }

  m_source = map.cells().data();
  m_revision = map.revision();
  m_width = map.width;
  m_height = map.height;
  m_rings.clear();
  m_vertices.clear();
  m_edges.clear();
  if (!valid(map)) {
    return true;
  }

  const auto& cells = map.cells();
  int w = map.width, h = map.height;
  m_edges.resize(cells.size());
  for (int i = 0; i < map.count; ++i) {
    int id = cells[i];
    if (!id || id > 255) {
      continue;
    }

    int x = i % w;
    if (i < w || cells[i - w] != id) {
      m_edges[i] |= 1;
    }

    if (x == w - 1 || cells[i + 1] != id) {
      m_edges[i] |= 2;
    }

    if (i >= map.count - w || cells[i + w] != id) {
      m_edges[i] |= 4;
    }

    if (!x || cells[i - 1] != id) {
      m_edges[i] |= 8;
    }
  }

  auto pending = m_edges;
  std::vector<RegionPoint> path;
  std::vector<int> position((size_t(w) + 1) * (size_t(h) + 1), -1);
  const auto offset = [w](RegionPoint p) {
    return size_t(p.y) * (size_t(w) + 1) + p.x;
  };

  for (int i = 0; i < map.count; ++i) {
    for (int start = 0; start < 4; ++start) {
      if (!(pending[i] & (1 << start))) {
        continue;
      }

      int id = cells[i], direction = start, index = i;
      RegionPoint p{i % w + corner[start].x, i / w + corner[start].y};
      for (;;) {
        position[offset(p)] = int(path.size());
        path.push_back(p);
        pending[index] &= ~(1 << direction);
        p.x += steps[direction].x;
        p.y += steps[direction].y;
        int seen = position[offset(p)];
        if (seen >= 0) {
          // A second visit splits a pinched contour into two simple rings.
          append(id, std::span(path).subspan(seen));
          while (path.size() > size_t(seen)) {
            position[offset(path.back())] = -1;
            path.pop_back();
          }

          if (!seen) {
            break;
          }
        }

        // Keep the filled cell on the right at diagonal-only contacts.
        for (int turn : {1, 0, 3}) {
          int next = (direction + turn) % 4;
          int x = p.x - corner[next].x, y = p.y - corner[next].y;
          if (x < 0 || x >= w || y < 0 || y >= h) {
            continue;
          }

          int cell = y * w + x;
          if (cells[cell] == id && (pending[cell] & (1 << next))) {
            direction = next;
            index = cell;
            break;
          }
        }
      }
    }
  }

  return true;
}

std::vector<RegionSpan> RegionPolygon::rasterize(std::span<const RegionPoint> points, int w, int h) {
  std::vector<RegionSpan> spans;
  if (points.size() < 3 || w <= 0 || h <= 0) {
    return spans;
  }

  auto [low, high] = std::ranges::minmax_element(points, {}, &RegionPoint::y);
  std::vector<int> crosses;
  // Odd/even scan conversion through tile centers. Include a center on
  // the left edge and exclude one on the right so adjacent fills agree.
  for (int y = glacier::util::max(0, low->y); y < glacier::util::min(h, high->y); ++y) {
    crosses.clear();
    auto a = points.back();
    for (auto b : points) {
      if ((a.y <= y) != (b.y <= y)) {
        const double x = a.x + (y + .5 - a.y) * (double(b.x) - a.x) / (double(b.y) - a.y);
        crosses.push_back(int(glacier::util::clamp(std::ceil(x - .5), 0., double(w))));
      }

      a = b;
    }

    std::ranges::sort(crosses);
    for (size_t i = 1; i < crosses.size(); i += 2) {
      if (crosses[i - 1] < crosses[i]) {
        spans.push_back({y, crosses[i - 1], crosses[i]});
      }
    }
  }

  return spans;
}

bool RegionPolygon::paint(MapDocument& map, std::span<const RegionPoint> points, int brush) {
  if (brush < 0 || brush > 255 || map.editing() || !valid(map)) {
    return false;
  }

  auto spans = rasterize(points, map.width, map.height);
  if (spans.empty()) {
    return false;
  }

  auto next = map.cells();
  for (auto span : spans) {
    std::fill_n(next.begin() + span.y * map.width + span.first, span.end - span.first, uint16_t(brush));
  }

  return map.applyLayer(std::move(next), brush ? glacier::tr("Paint region polygon") : glacier::tr("Erase region polygon"));
}

bool RegionTranslation::begin(const MapDocument& map, int index) {
  if (!valid(map) || map.editing() || index < 0 || index >= map.count || !map.cells()[index] || map.cells()[index] > 255) {
    return false;
  }

  m_width = map.width;
  m_height = map.height;
  m_source = map.cells().data();
  m_revision = map.revision();
  m_id = map.cells()[index];
  m_offset = {};
  m_low = m_high = {index % m_width, index / m_width};
  m_mask.assign(map.count, 0);
  m_cells.clear();
  m_cells.push_back(index);
  m_mask[index] = 1;
  for (size_t i = 0; i < m_cells.size(); ++i) {
    int x = m_cells[i] % m_width, y = m_cells[i] / m_width;
    m_low.x = glacier::util::min(m_low.x, x);
    m_high.x = glacier::util::max(m_high.x, x);
    m_low.y = glacier::util::min(m_low.y, y);
    m_high.y = glacier::util::max(m_high.y, y);
    for (auto step : steps) {
      int a = x + step.x, b = y + step.y;
      if (a < 0 || b < 0 || a >= m_width || b >= m_height) {
        continue;
      }

      int next = b * m_width + a;
      if (!m_mask[next] && map.cells()[next] == m_id) {
        m_mask[next] = 1;
        m_cells.push_back(next);
      }
    }
  }

  return true;
}

bool RegionTranslation::restrictTo(RegionPoint first, RegionPoint last) {
  if (!m_width || !m_height || m_offset != RegionPoint{}) {
    return false;
  }

  const int left = glacier::util::min(first.x, last.x), right = glacier::util::max(first.x, last.x);
  const int top = glacier::util::min(first.y, last.y), bottom = glacier::util::max(first.y, last.y);
  m_low = {m_width, m_height};
  m_high = {-1, -1};
  std::erase_if(m_cells, [&](int index) {
    int x = index % m_width, y = index / m_width;
    if (x < left || x > right || y < top || y > bottom) {
      m_mask[index] = 0;
      return true;
    }

    m_low.x = glacier::util::min(m_low.x, x);
    m_low.y = glacier::util::min(m_low.y, y);
    m_high.x = glacier::util::max(m_high.x, x);
    m_high.y = glacier::util::max(m_high.y, y);
    return false;
  });

  return !m_cells.empty();
}

void RegionTranslation::translate(int dx, int dy) {
  m_offset = {glacier::util::clamp(dx, -m_low.x, m_width - 1 - m_high.x), glacier::util::clamp(dy, -m_low.y, m_height - 1 - m_high.y)};
}

bool RegionTranslation::matches(const MapDocument& map) const {
  return m_source && map.cells().data() == m_source && map.revision() == m_revision && map.width == m_width && map.height == m_height;
}

bool RegionTranslation::covers(int x, int y) const {
  x -= m_offset.x;
  y -= m_offset.y;
  return x >= 0 && y >= 0 && x < m_width && y < m_height && m_mask[y * m_width + x];
}

int RegionTranslation::at(const MapDocument& map, int x, int y) const {
  if (!matches(map) || x < 0 || y < 0 || x >= m_width || y >= m_height) {
    return 0;
  }

  if (covers(x, y)) {
    return m_id;
  }

  int index = y * m_width + x;
  return m_mask[index] ? 0 : map.cells()[index];
}

bool RegionTranslation::commit(MapDocument& map) const {
  if (!matches(map) || m_offset == RegionPoint{}) {
    return false;
  }

  auto next = map.cells();
  // Clear before writing so the overlap of the old and new shapes survives.
  for (int index : m_cells) {
    next[index] = 0;
  }

  int shift = m_offset.y * m_width + m_offset.x;
  for (int index : m_cells) {
    next[index + shift] = uint16_t(m_id);
  }

  return map.applyLayer(std::move(next), glacier::tr("Move region polygon"));
}

bool RegionReshape::begin(const MapDocument& map, const RegionPolygon& polygons, const RegionRing& ring, size_t point, bool edge) {
  if (!valid(map) || map.editing() || point >= ring.count || ring.count < 4) {
    return false;
  }

  const auto vertices = polygons.vertices(ring);
  auto start = vertices[point], next = vertices[(point + 1) % ring.count];
  // Every traced edge keeps its island on the right, including at holes
  // and diagonal contacts. Pick the incident tile on that side of the edge.
  int x = start.x - (next.x < start.x || next.y > start.y);
  int y = start.y - (next.y < start.y || next.x < start.x);
  if (x < 0 || x >= map.width || y < 0 || y >= map.height || map.cells()[y * map.width + x] != ring.id || !m_island.begin(map, y * map.width + x)) {
    return false;
  }

  m_width = map.width;
  m_height = map.height;
  m_id = ring.id;
  m_first = point;
  m_last = edge ? (point + 1) % ring.count : point;
  m_sign = ring.hole() ? -1 : 1;
  m_start = start;
  m_end = vertices[m_last];
  m_offset = {};
  m_vertices.assign(vertices.begin(), vertices.end());
  m_changes.assign(map.count, 0);
  m_preview = RegionPolygon::rasterize(vertices, m_width, m_height);
  return true;
}

void RegionReshape::mark(std::span<const RegionSpan> spans, int value) {
  for (const auto& span : spans) {
    const int row = span.y * m_width;
    for (int x = span.first; x < span.end; ++x) {
      m_changes[row + x] += value;
    }
  }
}

void RegionReshape::translate(int dx, int dy) {
  if (m_vertices.empty()) {
    return;
  }

  if (m_first != m_last) {
    if (m_start.x == m_end.x) {
      dy = 0;
    } else {
      dx = 0;
    }
  }

  RegionPoint offset{glacier::util::clamp(dx, -glacier::util::min(m_start.x, m_end.x), m_width - glacier::util::max(m_start.x, m_end.x)),
                     glacier::util::clamp(dy, -glacier::util::min(m_start.y, m_end.y), m_height - glacier::util::max(m_start.y, m_end.y))};
  if (offset == m_offset) {
    return;
  }

  m_offset = offset;
  m_vertices[m_first] = {m_start.x + offset.x, m_start.y + offset.y};
  m_vertices[m_last] = {m_end.x + offset.x, m_end.y + offset.y};
  // Subtracting the previous preview keeps the accumulated difference
  // relative to the unedited ring, even when the pointer doubles back.
  mark(m_preview, -m_sign);
  m_preview = RegionPolygon::rasterize(m_vertices, m_width, m_height);
  mark(m_preview, m_sign);
}

bool RegionReshape::covers(int x, int y) const {
  if (x < 0 || x >= m_width || y < 0 || y >= m_height) {
    return false;
  }

  int change = m_changes[y * m_width + x];
  return change > 0 || (change == 0 && m_island.covers(x, y));
}

int RegionReshape::at(const MapDocument& map, int x, int y) const {
  if (!matches(map) || x < 0 || x >= m_width || y < 0 || y >= m_height) {
    return 0;
  }

  const int index = y * m_width + x;
  if (m_changes[index] > 0) {
    return m_id;
  }

  if (m_changes[index] < 0 && m_island.covers(x, y)) {
    return 0;
  }

  return map.cells()[index];
}

bool RegionReshape::commit(MapDocument& map) const {
  if (!matches(map) || m_offset == RegionPoint{}) {
    return false;
  }

  auto next = map.cells();
  for (int i = 0; i < map.count; ++i) {
    if (m_changes[i]) {
      next[i] = uint16_t(at(map, i % m_width, i / m_width));
    }
  }

  return map.applyLayer(std::move(next), glacier::tr("Reshape region polygon"));
}
} // namespace editor
