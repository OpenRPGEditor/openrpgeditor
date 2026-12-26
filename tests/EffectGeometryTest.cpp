#include "Editor/Graphics/EffectGeometry.hpp"
#include <cstdio>
#include <limits>

namespace {
std::array<editor::effect::Vertex, 4> makeQuad(float left, float top, float right, float bottom) {
  std::array<editor::effect::Vertex, 4> q{};
  for (int i = 0; i < 4; ++i) {
    const bool x = i % 2;
    const bool y = i >= 2;
    q[i].Pos = {float(x), float(y), 0};
    q[i].UV[0] = x ? right : left;
    q[i].UV[1] = y ? bottom : top;
    q[i].Col = {uint8_t(x ? 200 : 0), uint8_t(y ? 200 : 0), 0, 255};
  }

  return q;
}

float sample(float uv, editor::effect::Wrap mode) {
  if (mode == editor::effect::Wrap::Clamp) {
    return std::clamp(uv, 0.f, 1.f);
  }

  if (mode == editor::effect::Wrap::Mirror) {
    return 1 - std::abs(std::remainder(uv - 1, 2.f));
  }

  return uv - std::floor(uv);
}

bool check(const std::array<editor::effect::Vertex, 4>& q, editor::effect::Wrap mode, bool triangle) {
  std::vector<editor::effect::Vertex> result;
  if (!editor::effect::appendQuad(result, q, mode, triangle) || result.empty() || result.size() % 4) {
    return false;
  }

  float area = 0;
  for (size_t i = 0; i < result.size(); i += 4) {
    const auto& a = result[i];
    const auto& b = result[i + 1];
    const auto& c = result[i + 3];
    const float cross = (b.Pos.X - a.Pos.X) * (c.Pos.Y - a.Pos.Y) - (c.Pos.X - a.Pos.X) * (b.Pos.Y - a.Pos.Y);
    if (cross < -.00001f) {
      return false;
    }

    if (cross < .000001f) {
      continue;
    }

    area += cross * .5f;
    // Compare the interpolated sample at each triangle's centroid. Testing
    // only vertices misses a seam incorrectly stretched through a triangle.
    for (int axis = 0; axis < 2; ++axis) {
      const float t = axis ? (a.Pos.Y + b.Pos.Y + c.Pos.Y) / 3 : (a.Pos.X + b.Pos.X + c.Pos.X) / 3;
      const float uv = std::lerp(q[0].UV[axis], q[3].UV[axis], t);
      const float actual = (a.UV[axis] + b.UV[axis] + c.UV[axis]) / 3;
      if (std::abs(sample(uv, mode) - actual) > .0001f) {
        return false;
      }
    }
  }

  for (const auto& v : result) {
    if (!editor::effect::normalized(v) || std::abs(v.Col.R - 200 * v.Pos.X) > 1.1f || std::abs(v.Col.G - 200 * v.Pos.Y) > 1.1f) {
      return false;
    }
  }

  return std::abs(area - (triangle ? .5f : 1.f)) < .0001f;
}
} // namespace

int main() {
  for (const auto mode : {editor::effect::Wrap::Repeat, editor::effect::Wrap::Mirror, editor::effect::Wrap::Clamp}) {
    for (bool triangle : {false, true}) {
      if (!check(makeQuad(-1.5f, -.25f, 1.75f, 2.25f), mode, triangle) || !check(makeQuad(2, 1, -2, -1), mode, triangle) || !check(makeQuad(-2, -1, -1, 0), mode, triangle)) {
        std::fprintf(stderr, "Texture mapping failed for mode %d (triangle %d)\n", int(mode), int(triangle));
        return 1;
      }
    }
  }

  std::vector<editor::effect::Vertex> output;
  if (!editor::effect::appendQuad(output, makeQuad(0, 0, 1, 1), editor::effect::Wrap::Repeat, false) || output.size() != 4) {
    return 2;
  }

  for (float bad : {17.f, 65537.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
    auto quad = makeQuad(0, 0, 1, 1);
    quad[1].UV[0] = bad;
    if (editor::effect::appendQuad(output, quad, editor::effect::Wrap::Mirror, false)) {
      return 3;
    }
  }

  output.resize(editor::effect::VERTEX_LIMIT - 4);
  if (editor::effect::appendQuad(output, makeQuad(0, 0, 2, 2), editor::effect::Wrap::Repeat, false) || output.size() > editor::effect::VERTEX_LIMIT) {
    return 4;
  }

  return 0;
}
