#include "Editor/Graphics/EffectSpriteRenderer.hpp"
#include "Editor/Graphics/EffectAnimation.hpp"
#include "Editor/Graphics/EffectGeometry.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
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
namespace ef = Effekseer;
namespace fs = std::filesystem;
namespace common = EffekseerRenderer;
using effect::VERTEX_LIMIT;

std::optional<glacier::render::BlendMode> particleBlend(ef::AlphaBlendType type) {
  using enum ef::AlphaBlendType;
  switch (type) {
  case Blend:
    return glacier::render::BlendMode::AlphaBlend;
  case Add:
    return glacier::render::BlendMode::Additive;
  case Mul:
    return glacier::render::BlendMode::Multiply;
  case Sub:
    return glacier::render::BlendMode::Subtractive;
  case Opacity:
    return glacier::render::BlendMode::Opaque;
  default:
    return {};
  }
}

using effect::Polygon;
using effect::Vertex;
using Quad = std::array<glacier::render::Vertex2D, 4>;

class EffectTexture final : public ef::Backend::Texture {
public:
  explicit EffectTexture(glacier::Image value)
  : image(std::move(value)) {
    param_.Size[0] = image.width();
    param_.Size[1] = image.height();
  }

  glacier::Image image;
};
} // namespace

// EffekseerRendererCommon performs billboarding, depth offsets, sorting, spline
// interpolation and ring tessellation. Keep each group's world-space vertices
// until Draw finishes so unsupported materials never leave a partial effect.
class EffectSpriteRenderer::Backend final : public common::Renderer, private ef::ReferenceObject {
public:
  struct Group {
    size_t first;
    glacier::Image image;
    glacier::render::BlendMode blend;
    ef::CullingType culling;
    effect::Wrap wrap;
    bool triangles;
  };

  std::vector<common::SimpleVertex> vertices;
  std::vector<Group> groups;
  std::vector<Vertex> tiled;
  common::StandardRendererState state{};
  std::string& error;

  explicit Backend(std::string& message)
  : error(message) {
    ef::Matrix44 camera;
    camera.Translation(0, 0, -10);
    SetCameraMatrix(camera);
  }

  Backend* GetStandardRenderer() {
    return this;
  }

  const common::StandardRendererState& GetState() const {
    return state;
  }

  void BeginRenderingAndRenderingIfRequired(const common::StandardRendererState& next, int count, int& stride, void*& data) {
    data = nullptr;
    if (!error.empty() || count == 0) {
      return;
    }

    if (count < 0 || count % 4 || vertices.size() + count > VERTEX_LIMIT) {
      error = glacier::tr("Particle geometry exceeds the preview limit.");
      return;
    }

    if (!beginGroup(next, ef::CullingType::Double, false)) {
      return;
    }

    const auto first = vertices.size();
    vertices.resize(first + count);
    stride = sizeof(common::SimpleVertex);
    data = vertices.data() + first;
  }

  bool beginGroup(const common::StandardRendererState& next, ef::CullingType culling, bool triangles) {
    const auto& shader = next.Collector;
    // Effekseer's standard renderer omits the distortion pass when the host
    // hasn't supplied a background texture. Other nodes still draw normally.
    if (shader.IsBackgroundRequiredOnFirstPass && !GetBackground() && next.MaterialType == ef::RendererMaterialType::BackDistortion) {
      return false;
    }

    if (shader.ShaderType != common::RendererShaderType::Unlit) {
      error = glacier::tr("Advanced particle rendering needs the full effect renderer.");
      return false;
    }

    glacier::Image image;
    if (auto* texture = shader.Textures[0].Get()) {
      auto* source = dynamic_cast<EffectTexture*>(texture);
      if (!source) {
        error = glacier::tr("Invalid particle texture.");
        return false;
      }

      image = source->image.withFilter(shader.TextureFilterTypes[0] == ef::TextureFilterType::Nearest ? glacier::render::TextureFilter::Nearest : glacier::render::TextureFilter::Linear);
    }

    state.Collector = shader;
    const auto blend = particleBlend(next.AlphaBlend);
    if (!blend) {
      error = glacier::tr("Unsupported particle blend mode.");
      return false;
    }

    groups.push_back({vertices.size(), std::move(image), *blend, culling, shader.TextureWrapTypes[0], triangles});
    return true;
  }

  void EndRenderingAndRenderingIfRequired() {}

  int32_t GetSquareMaxCount() const override {
    return 4096;
  }

  ef::SpriteRendererRef CreateSpriteRenderer() override {
    return ef::MakeRefPtr<common::SpriteRendererBase<Backend, false>>(this);
  }

  ef::RingRendererRef CreateRingRenderer() override {
    return ef::MakeRefPtr<common::RingRendererBase<Backend, false>>(this);
  }

  ef::RibbonRendererRef CreateRibbonRenderer() override {
    return ef::MakeRefPtr<common::RibbonRendererBase<Backend, false>>(this);
  }

  ef::TrackRendererRef CreateTrackRenderer() override {
    return ef::MakeRefPtr<common::TrackRendererBase<Backend, false>>(this);
  }

  class Models final : public ef::ModelRenderer {
  public:
    explicit Models(Backend& backend)
    : m_backend(backend) {}

    void Rendering(const NodeParameter& node, const InstanceParameter& particle, void*) override {
      if (!m_backend.error.empty()) {
        return;
      }

      if (node.IsExternalMode || node.IsProceduralMode || node.EnableFalloff || node.EnableViewOffset || node.RenderingTransform.IsEnabled || node.RenderingCoordinateTransform.IsEnabled ||
          !node.BasicParameterPtr) {
        m_backend.error = glacier::tr("This model needs the full effect renderer.");
        return;
      }

      if (node.ModelIndex < 0 || node.ModelIndex >= node.EffectPointer->GetModelCount()) {
        m_backend.error = glacier::tr("Invalid particle model.");
        return;
      }

      const auto model = node.EffectPointer->GetModel(node.ModelIndex);
      if (!model || model->GetFrameCount() < 1 || particle.Time < 0) {
        m_backend.error = glacier::tr("Invalid particle model.");
        return;
      }

      const int frame = particle.Time % model->GetFrameCount();
      const int count = model->GetFaceCount(frame);
      if (count < 0 || size_t(count) > VERTEX_LIMIT / 4) {
        m_backend.error = glacier::tr("Particle geometry exceeds the preview limit.");
        return;
      }

      common::StandardRendererState material{};
      material.MaterialType = node.BasicParameterPtr->MaterialType;
      material.CopyMaterialFromParameterToState(&m_backend, node.EffectPointer, node.BasicParameterPtr);
      if (!m_backend.beginGroup(material, node.Culling, true)) {
        return;
      }

      using ef::SIMD::Vec3f;
      const Vec3f front(m_backend.GetCameraFrontDirection());
      auto matrix = particle.SRTMatrix43;
      if (node.Billboard != ef::BillboardType::Fixed) {
        Vec3f scale;
        Vec3f right;
        Vec3f normal;
        common::CalcBillboard(node.Billboard, matrix, scale, right, normal, particle.SRTMatrix43, front, particle.Direction);
        matrix = ef::SIMD::Mat43f::Scaling(scale) * matrix;
      }

      const float scale = node.Magnification;
      matrix = ef::SIMD::Mat43f::Scaling(Vec3f(scale, scale, node.IsRightHand ? scale : -scale)) * matrix;
      common::ApplyDepthParameters(matrix, front, Vec3f(m_backend.GetCameraPosition()), node.DepthParameterPtr, node.IsRightHand);

      // Reuse each transformed vertex across adjacent triangles, as in the
      // native unlit model vertex shader. UV1 is relative to the particle UV.
      const auto* vertices = model->GetVertexes(frame);
      const int vertexCount = model->GetVertexCount(frame);
      if (vertexCount <= 0 || size_t(vertexCount) > VERTEX_LIMIT) {
        m_backend.error = glacier::tr("Invalid particle model.");
        return;
      }

      m_transformed.resize(vertexCount);
      for (int i = 0; i < vertexCount; ++i) {
        const auto& source = vertices[i];
        const auto pos = Vec3f::Transform(Vec3f(source.Position), matrix);
        auto& v = m_transformed[i];
        v.Pos = {pos.GetX(), pos.GetY(), pos.GetZ()};
        v.Col = ef::Color::Mul(source.VColor, particle.AllColor);
        v.UV[0] = particle.UV.X + particle.UV.Width * source.UV1.X;
        v.UV[1] = particle.UV.Y + particle.UV.Height * source.UV1.Y;
      }

      auto& output = m_backend.vertices;
      if (output.size() + size_t(count) * 4 > VERTEX_LIMIT) {
        m_backend.error = glacier::tr("Particle geometry exceeds the preview limit.");
        return;
      }

      const auto* faces = model->GetFaces(frame);
      for (int i = 0; i < count; ++i) {
        const auto& face = faces[i].Indexes;
        for (int index : face) {
          if (index < 0 || index >= vertexCount) {
            m_backend.error = glacier::tr("Invalid particle model.");
            return;
          }
        }

        output.push_back(m_transformed[face[0]]);
        output.push_back(m_transformed[face[1]]);
        output.push_back(m_transformed[face[2]]);
        output.push_back(m_transformed[face[2]]);
      }
    }

  private:
    Backend& m_backend;
    std::vector<common::SimpleVertex> m_transformed;
  };

  ef::ModelRendererRef CreateModelRenderer() override {
    return ef::MakeRefPtr<Models>(*this);
  }

  // Glacier owns the GPU resources, render passes and device lifecycle.
  ef::TextureLoaderRef CreateTextureLoader(ef::FileInterfaceRef) override {
    return {};
  }

  ef::MaterialLoaderRef CreateMaterialLoader(ef::FileInterfaceRef) override {
    return {};
  }

  ef::ModelLoaderRef CreateModelLoader(ef::FileInterfaceRef files) override {
    return common::CreateModelLoader(nullptr, files);
  }

  void OnLostDevice() override {}

  void OnResetDevice() override {}

  void SetRestorationOfStatesFlag(bool) override {}

  void ResetRenderState() override {}

  common::DistortingCallback* GetDistortingCallback() override {
    return nullptr;
  }

  void SetDistortingCallback(common::DistortingCallback*) override {}

  bool BeginRendering() override {
    vertices.clear();
    groups.clear();
    return true;
  }

  bool EndRendering() override {
    if (!error.empty()) {
      return false;
    }

    if (std::ranges::all_of(vertices, effect::normalized)) {
      return true;
    }

    // Keep ordinary effects on the original buffer. For tiled effects commit
    // all groups together, after checking the total expanded vertex budget.
    tiled.clear();
    for (size_t i = 0; i < groups.size(); ++i) {
      auto& group = groups[i];
      const auto start = group.first;
      const auto end = i + 1 < groups.size() ? groups[i + 1].first : vertices.size();
      group.first = tiled.size();
      for (size_t first = start; first < end; first += 4) {
        const std::span<const Vertex, 4> quad(vertices.data() + first, 4);
        if (!effect::appendQuad(tiled, quad, group.wrap, group.triangles)) {
          error = glacier::tr("Particle geometry exceeds the preview geometry or texture limits.");
          return false;
        }
      }
    }

    vertices.swap(tiled);
    return true;
  }

  int AddRef() override {
    return ef::ReferenceObject::AddRef();
  }

  int GetRef() override {
    return ef::ReferenceObject::GetRef();
  }

  int Release() override {
    return ef::ReferenceObject::Release();
  }
};

EffectSpriteRenderer::EffectSpriteRenderer(ef::Manager& manager)
: m_backend(ef::MakeRefPtr<Backend>(m_error)) {
  manager.SetSpriteRenderer(m_backend->CreateSpriteRenderer());
  manager.SetRingRenderer(m_backend->CreateRingRenderer());
  manager.SetRibbonRenderer(m_backend->CreateRibbonRenderer());
  manager.SetModelRenderer(m_backend->CreateModelRenderer());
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
  case Model:
  case Sprite: {
    const auto p = node.GetBasicRenderParameter();
    if (p.MaterialType == ef::RendererMaterialType::BackDistortion && !m_backend->GetBackground()) {
      break;
    }

    // With depth testing disabled, OpenGL never writes depth even if ZWrite is set.
    if (p.MaterialType != ef::RendererMaterialType::Default || p.Distortion || p.SoftParticleDistanceFar != 0 || p.SoftParticleDistanceNear != 0 || (p.ZWrite && p.ZTest) || p.EmissiveScaling != 1) {
      m_error = glacier::tr("This material needs the full effect renderer.");
      return false;
    }

    if (!particleBlend(p.AlphaBlend)) {
      m_error = glacier::tr("Unsupported particle blend mode.");
      return false;
    }

    break;
  }
  default:
    m_error = glacier::tr("Unsupported particle geometry.");
    return false;
  }

  for (int i = 0; i < node.GetChildrenCount(); ++i) {
    if (!supported(*node.GetChild(i))) {
      return false;
    }
  }

  return true;
}

bool EffectSpriteRenderer::load(const ef::EffectRef& effect, const fs::path& file) {

  m_error.clear();
  if (!effect || !effect->GetRoot() || !supported(*effect->GetRoot())) {
    return false;
  }

  const auto resourcePath = [&file](const char16_t* path) -> fs::path {
    if (!path) {
      return {};
    }

    auto name = fs::path(path).generic_string();
    std::ranges::replace(name, '\\', '/');
    const auto relative = fs::path(name).lexically_normal();
    if (relative.is_absolute() || relative.has_root_name() || relative.empty() || *relative.begin() == "..") {
      return {};
    }

    return file.parent_path() / relative;
  };

  if (effect->GetModelCount() > 0) {
    const auto loader = m_backend->CreateModelLoader(nullptr);
    for (int i = 0; i < effect->GetModelCount(); ++i) {
      const auto path = resourcePath(effect->GetModelPath(i));
      const auto model = path.empty() ? ef::ModelRef{} : loader->Load(path.u16string().c_str());
      if (!model || model->GetFrameCount() <= 0) {
        m_error = glacier::trFormat("Could not load particle model {}.", path.filename().string());
        return false;
      }

      effect->SetModel(i, model);
    }
  }

  for (int i = 0; i < effect->GetColorImageCount(); ++i) {
    const auto path = resourcePath(effect->GetColorImagePath(i));
    if (path.empty()) {
      m_error = glacier::tr("Invalid effect texture path.");
      return false;
    }

    auto image = glacier::Image::loadPNG(path.string());
    if (image.isNull()) {
      m_error = glacier::trFormat("Could not load particle texture {}.", path.filename().string());
      return false;
    }

    auto texture = ef::MakeRefPtr<ef::Texture>();
    texture->SetBackend(ef::MakeRefPtr<EffectTexture>(std::move(image)));
    effect->SetTexture(i, ef::TextureType::Color, texture);
  }

  return true;
}

namespace {
// The MZ camera translates by -10 on Z. The unlit vertex shader multiplies
// the result by the projection matrix for a 4096-pixel square viewport.
constexpr float PROJECTION_SIZE = 4096.F;

struct Camera {
  glacier::Vec2 center;
  glacier::Vec2 scale;
  float perspective;
  float verticalAxis;

  float w(const Vertex& v) const {
    return 1 + (10 - v.Pos.Z) * perspective;
  }

  glacier::render::Vertex2D project(const Vertex& v) const {
    const float factor = (PROJECTION_SIZE / 2) / w(v);
    const auto& c = v.Col;
    glacier::render::Vertex2D out;
    out.position = {.x = (center.x + (factor * v.Pos.X)) / scale.x, .y = (center.y + (verticalAxis * factor * v.Pos.Y)) / scale.y};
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

    if (high < nearDepth || low > farDepth) {
      return true;
    }

    if (low >= nearDepth && high <= farDepth && high <= low * maxDepthRatio) {
      return submit(Quad{project(vertices[0]), project(vertices[1]), project(vertices[3]), project(vertices[2])});
    }

    // Match the two triangles in Effekseer's generated index buffer.
    constexpr int indices[][3] = {{0, 1, 3}, {0, 3, 2}};
    const float end = std::min(high, farDepth);
    for (float start = std::max(low, nearDepth); start < end;) {
      const float stop = std::min(end, start * maxDepthRatio);
      for (const auto& triangle : indices) {
        Polygon piece{{vertices[triangle[0]], vertices[triangle[1]], vertices[triangle[2]]}};
        piece.clip([&](const Vertex& v) {
          return w(v) - start;
        });

        piece.clip([&](const Vertex& v) {
          return stop - w(v);
        });

        const auto& polygon = piece.points;
        const int count = piece.count;
        for (int i = 2; i < count; i += 2) {
          if (!submit(Quad{project(polygon[0]), project(polygon[i - 1]), project(polygon[i]), project(polygon[std::min(i + 1, count - 1)])})) {
            return false;
          }
        }
      }

      start = stop;
    }

    return true;
  }
};
} // namespace

bool EffectSpriteRenderer::draw(glacier::render::Renderer& renderer, ef::Manager& manager, const EffectAnimation& animation) {
  const auto& metrics = renderer.window().displayMetrics();
  if (!metrics.pixelWidth || !metrics.pixelHeight) {
    return true;
  }

  const glacier::Vec2 center{
      .x = (static_cast<float>(metrics.pixelWidth) * .5F) + static_cast<float>(animation.offsetX),
      .y = (static_cast<float>(metrics.pixelHeight) * .5F) - static_cast<float>(animation.offsetY),
  };
  return drawProjected(renderer, manager, center, metrics.effectiveRenderScale(), PROJECTION_SIZE / static_cast<float>(metrics.pixelHeight), 1.F);
}

bool EffectSpriteRenderer::drawIn(glacier::render::Renderer& renderer, ef::Manager& manager, const EffectAnimation& animation, glacier::Rect viewport, float gameHeight, float anchorY) {
  if (viewport.width <= 0 || viewport.height <= 0 || gameHeight <= 0) {
    return false;
  }

  // In the editor target offsets run down from the anchor, while particle Y points up.
  const float scale = gameHeight / viewport.height;
  const glacier::Vec2 center{
      .x = ((viewport.x + (viewport.width * .5F)) * scale) + static_cast<float>(animation.offsetX),
      .y = ((viewport.y + (viewport.height * .5F)) * scale) + anchorY + static_cast<float>(animation.offsetY),
  };
  renderer.pushClipRect(viewport);
  const bool success = drawProjected(renderer, manager, center, {.x = scale, .y = scale}, PROJECTION_SIZE / gameHeight, -1.F);
  renderer.popClipRect();
  return success;
}

bool EffectSpriteRenderer::drawProjected(glacier::render::Renderer& renderer, ef::Manager& manager, glacier::Vec2 center, glacier::Vec2 scale, float perspective, float verticalAxis) {
  m_backend->BeginRendering();
  manager.Draw();
  if (!m_backend->EndRendering()) {
    return false;
  }

  const Camera camera{.center = center, .scale = scale, .perspective = perspective, .verticalAxis = verticalAxis};
  const auto& vertices = m_backend->vertices;
  for (const auto& v : vertices) {
    if (!std::isfinite(v.Pos.X) || !std::isfinite(v.Pos.Y) || !std::isfinite(camera.w(v))) {
      m_error = glacier::tr("Invalid particle coordinates.");
      return false;
    }
  }

  size_t remaining = VERTEX_LIMIT / 4;
  const auto& groups = m_backend->groups;
  for (size_t i = 0; i < groups.size(); ++i) {
    const auto& group = groups[i];
    const auto end = i + 1 < groups.size() ? groups[i + 1].first : vertices.size();
    const auto submit = [&](const Quad& quad) {
      // Reverse winding with the viewport so model faces stay visible.
      if (group.culling != ef::CullingType::Double) {
        const auto& a = quad[0].position;
        const auto& b = quad[1].position;
        const auto& c = quad[2].position;
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (area == 0 || (area * verticalAxis < 0) == (group.culling == ef::CullingType::Front)) {
          return true;
        }
      }

      if (!remaining) {
        return false;
      }

      --remaining;
      return renderer.drawImageQuad(quad, group.image, group.blend);
    };

    for (size_t first = group.first; first < end; first += 4) {
      if (!camera.draw(vertices.data() + first, submit)) {
        m_error = glacier::tr("Could not submit the particle image.");
        return false;
      }
    }
  }

  return true;
}
} // namespace editor
