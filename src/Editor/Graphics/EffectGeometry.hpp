#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <Effekseer.h>
#include <EffekseerRendererCommon/EffekseerRenderer.CommonUtils.h>
#include <span>
#include <vector>

namespace editor::effect {
using Vertex = EffekseerRenderer::SimpleVertex;
using Wrap = Effekseer::TextureWrapType;
inline constexpr size_t VERTEX_LIMIT = 1u << 20;

inline Vertex interpolate(const Vertex& a, const Vertex& b, float t) {
  Vertex out{};
  out.Pos = a.Pos + (b.Pos - a.Pos) * t;
  out.UV[0] = std::lerp(a.UV[0], b.UV[0], t);
  out.UV[1] = std::lerp(a.UV[1], b.UV[1], t);
  const auto channel = [t](float x, float y) {
    return static_cast<uint8_t>(std::lerp(x, y, t) + .5f);
  };

  out.Col = {channel(a.Col.R, b.Col.R), channel(a.Col.G, b.Col.G), channel(a.Col.B, b.Col.B), channel(a.Col.A, b.Col.A)};
  return out;
}

// A triangle clipped to a texture tile has at most seven corners.
struct Polygon {
  std::array<Vertex, 7> points;
  int count = 3;

  template <class Distance>
  void clip(Distance distance) {
    if (count < 3) {
      return;
    }

    const auto input = points;
    const int size = count;
    count = 0;
    for (int i = 0; i < size; ++i) {
      const auto& a = input[(i + size - 1) % size];
      const auto& b = input[i];
      const float da = distance(a);
      const float db = distance(b);
      if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
        points[count++] = interpolate(a, b, da / (da - db));
      }

      if (db >= 0) {
        points[count++] = b;
      }
    }
  }
};

inline bool normalized(const Vertex& v) {
  return v.UV[0] >= 0 && v.UV[0] <= 1 && v.UV[1] >= 0 && v.UV[1] <= 1;
}

// Clamp has two transitions (0 and 1). Repeat and mirror have a transition
// at every integer, with odd tiles reversed for mirror, including negative UVs.
inline float localUV(float uv, int tile, Wrap wrap) {
  if (wrap == Wrap::Clamp) {
    return std::clamp(uv, 0.f, 1.f);
  }

  const float local = std::clamp(uv - tile, 0.f, 1.f);
  return wrap == Wrap::Mirror && tile % 2 != 0 ? 1 - local : local;
}

inline bool appendTile(std::vector<Vertex>& output, Polygon piece, int x, int y, Wrap wrap) {
  for (int i = 0; i < piece.count; ++i) {
    auto& v = piece.points[i];
    v.UV[0] = localUV(v.UV[0], x, wrap);
    v.UV[1] = localUV(v.UV[1], y, wrap);
  }

  for (int i = 2; i < piece.count; ++i) {
    if (output.size() + 4 > VERTEX_LIMIT) {
      return false;
    }

    output.push_back(piece.points[0]);
    output.push_back(piece.points[i - 1]);
    output.push_back(piece.points[i]);
    output.push_back(piece.points[i]);
  }

  return true;
}

inline bool splitTriangle(std::vector<Vertex>& output, const Vertex& a, const Vertex& b, const Vertex& c, Wrap wrap) {
  int lo[2]{};
  int hi[2]{};
  for (int axis = 0; axis < 2; ++axis) {
    const float low = std::min({a.UV[axis], b.UV[axis], c.UV[axis]});
    const float high = std::max({a.UV[axis], b.UV[axis], c.UV[axis]});
    if (high - low > 16) {
      return false;
    }

    lo[axis] = int(std::floor(low));
    hi[axis] = std::max(lo[axis], int(std::ceil(high)) - 1);
    if (wrap == Wrap::Clamp) {
      lo[axis] = std::clamp(lo[axis], -1, 1);
      hi[axis] = std::clamp(hi[axis], -1, 1);
    }
  }

  for (int y = lo[1]; y <= hi[1]; ++y) {
    for (int x = lo[0]; x <= hi[0]; ++x) {
      Polygon piece{{a, b, c}};
      if (x > lo[0]) {
        piece.clip([&](const Vertex& v) {
          return v.UV[0] - x;
        });
      }

      if (x < hi[0]) {
        piece.clip([&](const Vertex& v) {
          return x + 1 - v.UV[0];
        });
      }

      if (y > lo[1]) {
        piece.clip([&](const Vertex& v) {
          return v.UV[1] - y;
        });
      }

      if (y < hi[1]) {
        piece.clip([&](const Vertex& v) {
          return y + 1 - v.UV[1];
        });
      }

      if (!appendTile(output, piece, x, y, wrap)) {
        return false;
      }
    }
  }

  return true;
}

// Split before projection. Wrapping only the corners would stretch a single
// sample across each seam instead of interpolating in the original UV space.
inline bool appendQuad(std::vector<Vertex>& output, std::span<const Vertex, 4> quad, Wrap wrap, bool triangle) {
  if (output.size() + 4 > VERTEX_LIMIT) {
    return false;
  }

  if (std::ranges::all_of(quad, normalized)) {
    output.insert(output.end(), quad.begin(), quad.end());
    return true;
  }

  for (const auto& v : quad) {
    for (float uv : v.UV) {
      if (!(std::abs(uv) <= 65536)) {
        return false;
      }
    }
  }

  return splitTriangle(output, quad[0], quad[1], quad[3], wrap) && (triangle || splitTriangle(output, quad[0], quad[3], quad[2], wrap));
}
} // namespace editor::effect
