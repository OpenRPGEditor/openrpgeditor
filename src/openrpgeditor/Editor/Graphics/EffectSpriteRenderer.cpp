#include "Editor/Graphics/EffectSpriteRenderer.hpp"
#include "Editor/Graphics/EffectAnimation.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cmath>
#include <EffekseerRendererCommon/EffekseerRenderer.RibbonRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.RingRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.SpriteRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.TrackRendererBase.h>
#include <limits>
#include <optional>

namespace editor {
namespace {
using namespace glacier;
namespace ef = Effekseer;
namespace fs = std::filesystem;
namespace common = EffekseerRenderer;
constexpr size_t vertexLimit = 1u << 20;

std::optional<render::BlendMode> particleBlend(ef::AlphaBlendType type) {
  using enum ef::AlphaBlendType;
  switch (type) {
  case Blend:
    return render::BlendMode::AlphaBlend;
  case Add:
    return render::BlendMode::Additive;
  case Mul:
    return render::BlendMode::Multiply;
  case Sub:
    return render::BlendMode::Subtractive;
  case Opacity:
    return render::BlendMode::Opaque;
  default:
    return {};
  }
}

class EffectTexture final : public ef::Backend::Texture {
public:
  explicit EffectTexture(Image value)
  : image(std::move(value)) {
    param_.Size[0] = image.width();
    param_.Size[1] = image.height();
  }
  Image image;
};
} // namespace

// EffekseerRendererCommon performs billboarding, depth offsets, sorting, spline
// interpolation and ring tessellation. Keep each group's world-space vertices
// until Draw finishes so unsupported materials never leave a partial effect.
class EffectSpriteRenderer::Backend final : public common::Renderer, private ef::ReferenceObject {
public:
  struct Group {
    size_t first;
    Image image;
    render::BlendMode blend;
  };
  std::vector<common::SimpleVertex> vertices;
  std::vector<Group> groups;
  common::StandardRendererState state{};
  std::string& error;
  explicit Backend(std::string& message)
  : error(message) {
    ef::Matrix44 camera;
    camera.Translation(0, 0, -10);
    SetCameraMatrix(camera);
  }
  Backend* GetStandardRenderer() { return this; }
  const common::StandardRendererState& GetState() const { return state; }
  void BeginRenderingAndRenderingIfRequired(const common::StandardRendererState& next, int count, int& stride, void*& data) {
    data = nullptr;
    if (!error.empty() || count == 0)
      return;
    if (count < 0 || count % 4 || vertices.size() + count > vertexLimit) {
      error = tr("Particle geometry exceeds the preview limit.");
      return;
    }
    const auto& shader = next.Collector;
    if (shader.ShaderType != common::RendererShaderType::Unlit) {
      error = tr("Advanced particle rendering needs the full effect renderer.");
      return;
    }
    Image image;
    if (auto* texture = shader.Textures[0].Get()) {
      auto* source = dynamic_cast<EffectTexture*>(texture);
      if (!source) {
        error = tr("Invalid particle texture.");
        return;
      }
      image = source->image.withFilter(shader.TextureFilterTypes[0] == ef::TextureFilterType::Nearest ? render::TextureFilter::Nearest : render::TextureFilter::Linear);
    }
    state.Collector = shader;
    const auto first = vertices.size();
    const auto blend = particleBlend(next.AlphaBlend);
    if (!blend) {
      error = tr("Unsupported particle blend mode.");
      return;
    }
    groups.push_back({first, std::move(image), *blend});
    vertices.resize(first + count);
    stride = sizeof(common::SimpleVertex);
    data = vertices.data() + first;
  }
  void EndRenderingAndRenderingIfRequired() {}
  int32_t GetSquareMaxCount() const override { return 4096; }
  ef::SpriteRendererRef CreateSpriteRenderer() override { return ef::MakeRefPtr<common::SpriteRendererBase<Backend, false>>(this); }
  ef::RingRendererRef CreateRingRenderer() override { return ef::MakeRefPtr<common::RingRendererBase<Backend, false>>(this); }
  ef::RibbonRendererRef CreateRibbonRenderer() override { return ef::MakeRefPtr<common::RibbonRendererBase<Backend, false>>(this); }
  ef::TrackRendererRef CreateTrackRenderer() override { return ef::MakeRefPtr<common::TrackRendererBase<Backend, false>>(this); }

  // Glacier owns the GPU resources, render passes and device lifecycle.
  ef::ModelRendererRef CreateModelRenderer() override { return {}; }
  ef::TextureLoaderRef CreateTextureLoader(ef::FileInterfaceRef) override { return {}; }
  ef::MaterialLoaderRef CreateMaterialLoader(ef::FileInterfaceRef) override { return {}; }
  ef::ModelLoaderRef CreateModelLoader(ef::FileInterfaceRef) override { return {}; }
  void OnLostDevice() override {}
  void OnResetDevice() override {}
  void SetRestorationOfStatesFlag(bool) override {}
  void ResetRenderState() override {}
  common::DistortingCallback* GetDistortingCallback() override { return nullptr; }
  void SetDistortingCallback(common::DistortingCallback*) override {}
  bool BeginRendering() override {
    vertices.clear();
    groups.clear();
    return true;
  }
  bool EndRendering() override { return error.empty(); }
  int AddRef() override { return ef::ReferenceObject::AddRef(); }
  int GetRef() override { return ef::ReferenceObject::GetRef(); }
  int Release() override { return ef::ReferenceObject::Release(); }
};

EffectSpriteRenderer::EffectSpriteRenderer(ef::Manager& manager)
: m_backend(ef::MakeRefPtr<Backend>(m_error)) {
  manager.SetSpriteRenderer(m_backend->CreateSpriteRenderer());
  manager.SetRingRenderer(m_backend->CreateRingRenderer());
  manager.SetRibbonRenderer(m_backend->CreateRibbonRenderer());
  manager.SetTrackRenderer(m_backend->CreateTrackRenderer());
}
EffectSpriteRenderer::~EffectSpriteRenderer() = default;

bool EffectSpriteRenderer::supported(ef::EffectNode& node) {
  using enum ef::EffectNodeType;
  switch (node.GetType()) {
  case Root:
  case NoneType:
    break;
  case Ribbon:
  case Ring:
  case Track:
  case Sprite: {
    const auto p = node.GetBasicRenderParameter();
    if (p.MaterialType != ef::RendererMaterialType::Default || p.Distortion || p.SoftParticleDistanceFar != 0 || p.SoftParticleDistanceNear != 0 || p.ZWrite || p.EmissiveScaling != 1) {
      m_error = tr("This material needs the full effect renderer.");
      return false;
    }
    if (!particleBlend(p.AlphaBlend)) {
      m_error = tr("Unsupported particle blend mode.");
      return false;
    }
    break;
  }
  default:
    m_error = tr("Models need the full effect renderer.");
    return false;
  }
  for (int i = 0; i < node.GetChildrenCount(); ++i)
    if (!supported(*node.GetChild(i)))
      return false;
  return true;
}

bool EffectSpriteRenderer::load(const ef::EffectRef& effect, const fs::path& file) {

  m_error.clear();
  if (!effect || !effect->GetRoot() || !supported(*effect->GetRoot()))
    return false;
  for (int i = 0; i < effect->GetColorImageCount(); ++i) {
    const auto* path = effect->GetColorImagePath(i);
    if (!path)
      return false;
    auto name = fs::path(path).generic_string();
    std::ranges::replace(name, '\\', '/');
    const auto relative = fs::path(name).lexically_normal();
    if (relative.is_absolute() || relative.has_root_name() || relative.empty() || *relative.begin() == "..") {
      m_error = tr("Invalid effect texture path.");
      return false;
    }
    auto image = Image::loadPNG((file.parent_path() / relative).string());
    if (image.isNull()) {
      m_error = trFormat("Could not load particle texture {}.", name);
      return false;
    }
    auto texture = ef::MakeRefPtr<ef::Texture>();
    texture->SetBackend(ef::MakeRefPtr<EffectTexture>(std::move(image)));
    effect->SetTexture(i, ef::TextureType::Color, texture);
  }
  return true;
}

namespace {
using Vertex = common::SimpleVertex;
using Quad = std::array<render::Vertex2D, 4>;

Vertex interpolate(const Vertex& a, const Vertex& b, float t) {
  Vertex out{};
  out.Pos = a.Pos + (b.Pos - a.Pos) * t;
  out.UV[0] = std::lerp(a.UV[0], b.UV[0], t);
  out.UV[1] = std::lerp(a.UV[1], b.UV[1], t);
  const auto channel = [t](float x, float y) { return static_cast<uint8_t>(std::lerp(x, y, t) + .5f); };
  out.Col = {channel(a.Col.R, b.Col.R), channel(a.Col.G, b.Col.G), channel(a.Col.B, b.Col.B), channel(a.Col.A, b.Col.A)};
  return out;
}

// The MZ camera translates by -10 on Z. The unlit vertex shader multiplies
// the result by the projection matrix for a 4096-pixel square viewport.
struct Camera {
  Vec2 center;
  Vec2 scale;
  float perspective;

  float w(const Vertex& v) const { return 1 + (10 - v.Pos.Z) * perspective; }
  render::Vertex2D project(const Vertex& v) const {
    const float factor = 2048 / w(v);
    const auto& c = v.Col;
    render::Vertex2D out;
    out.position = {(center.x + factor * v.Pos.X) / scale.x, (center.y + factor * v.Pos.Y) / scale.y};
    out.uv = {std::clamp(v.UV[0], 0.f, 1.f), std::clamp(v.UV[1], 0.f, 1.f)};
    out.colorABGR = uint32_t(c.R) | (uint32_t(c.G) << 8) | (uint32_t(c.B) << 16) | (uint32_t(c.A) << 24);
    return out;
  }

  // Clip against -w <= z <= w before dividing. Glacier interpolates attributes
  // in screen space, so split steeply tilted surfaces into bands of similar w.
  template <class Submit>
  bool draw(const Vertex* vertices, Submit submit) const {
    constexpr float maxDepthRatio = 1.04f;
    const float nearDepth = 1 / (1 + perspective);
    const float farDepth = perspective < 1 ? 1 / (1 - perspective) : std::numeric_limits<float>::max();
    float low = w(vertices[0]);
    float high = low;
    for (int i = 1; i < 4; ++i) {
      const float depth = w(vertices[i]);
      low = std::min(low, depth);
      high = std::max(high, depth);
    }
    if (high < nearDepth || low > farDepth)
      return true;
    if (low >= nearDepth && high <= farDepth && high <= low * maxDepthRatio)
      return submit(Quad{project(vertices[0]), project(vertices[1]), project(vertices[3]), project(vertices[2])});

    // Match the two triangles in Effekseer's generated index buffer.
    constexpr int indices[][3] = {{3, 1, 0}, {3, 0, 2}};
    const float end = std::min(high, farDepth);
    for (float start = std::max(low, nearDepth); start < end;) {
      const float stop = std::min(end, start * maxDepthRatio);
      for (const auto& triangle : indices) {
        std::array<Vertex, 5> polygon{vertices[triangle[0]], vertices[triangle[1]], vertices[triangle[2]]};
        int count = 3;
        for (const float limit : {start, stop}) {
          if (count < 3)
            break;
          const auto input = polygon;
          const int size = count;
          count = 0;
          const auto inside = [&](float depth) { return limit == start ? depth >= limit : depth <= limit; };
          for (int i = 0; i < size; ++i) {
            const auto& a = input[(i + size - 1) % size];
            const auto& b = input[i];
            const auto wa = w(a);
            const auto wb = w(b);
            if (inside(wa) != inside(wb))
              polygon[count++] = interpolate(a, b, (limit - wa) / (wb - wa));
            if (inside(wb))
              polygon[count++] = b;
          }
        }
        for (int i = 2; i < count; i += 2) {
          if (!submit(Quad{project(polygon[0]), project(polygon[i - 1]), project(polygon[i]), project(polygon[std::min(i + 1, count - 1)])}))
            return false;
        }
      }
      start = stop;
    }
    return true;
  }
};
} // namespace

bool EffectSpriteRenderer::draw(render::Renderer& renderer, ef::Manager& manager, const EffectAnimation& animation) {
  const auto& metrics = renderer.window().displayMetrics();
  if (!metrics.pixelWidth || !metrics.pixelHeight)
    return true;
  m_backend->BeginRendering();
  manager.Draw();
  if (!m_backend->EndRendering())
    return false;

  const Vec2 center{float(metrics.pixelWidth / 2) + animation.offsetX, float(metrics.pixelHeight / 2) - animation.offsetY};
  const Camera camera{center, metrics.effectiveRenderScale(), 4096.f / float(metrics.pixelHeight)};
  const auto& vertices = m_backend->vertices;
  for (const auto& v : vertices) {
    if (!(v.UV[0] >= -.00001f && v.UV[0] <= 1.00001f && v.UV[1] >= -.00001f && v.UV[1] <= 1.00001f)) {
      m_error = tr("Repeated or mirrored particle UVs need the full effect renderer.");
      return false;
    }
    if (!std::isfinite(v.Pos.X) || !std::isfinite(v.Pos.Y) || !std::isfinite(camera.w(v))) {
      m_error = tr("Invalid particle coordinates.");
      return false;
    }
  }

  size_t remaining = vertexLimit / 4;
  const auto& groups = m_backend->groups;
  for (size_t i = 0; i < groups.size(); ++i) {
    const auto& group = groups[i];
    const auto end = i + 1 < groups.size() ? groups[i + 1].first : vertices.size();
    const auto submit = [&](const Quad& quad) {
      if (!remaining)
        return false;
      --remaining;
      return renderer.drawImageQuad(quad, group.image, group.blend);
    };
    for (size_t first = group.first; first < end; first += 4) {
      if (!camera.draw(vertices.data() + first, submit)) {
        m_error = tr("Could not submit the particle image.");
        return false;
      }
    }
  }
  return true;
}
} // namespace editor
