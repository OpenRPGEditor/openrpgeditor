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

// A triangle clipped to a texture tile has at most seven corners.
struct Polygon {
  std::array<Vertex, 7> points;
  int count = 3;
  template <class Distance>
  void clip(Distance distance) {
    if (count < 3)
      return;
    const auto input = points;
    const int size = count;
    count = 0;
    for (int i = 0; i < size; ++i) {
      const auto& a = input[(i + size - 1) % size];
      const auto& b = input[i];
      const float da = distance(a);
      const float db = distance(b);
      if ((da < 0 && db > 0) || (da > 0 && db < 0))
        points[count++] = interpolate(a, b, da / (da - db));
      if (db >= 0)
        points[count++] = b;
    }
  }
};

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
    ef::CullingType culling{ef::CullingType::Double};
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
    if (!beginGroup(next, ef::CullingType::Double))
      return;
    const auto first = vertices.size();
    vertices.resize(first + count);
    stride = sizeof(common::SimpleVertex);
    data = vertices.data() + first;
  }
  bool beginGroup(const common::StandardRendererState& next, ef::CullingType culling) {
    const auto& shader = next.Collector;
    // Effekseer's standard renderer omits the distortion pass when the host
    // hasn't supplied a background texture. Other nodes still draw normally.
    if (shader.IsBackgroundRequiredOnFirstPass && !GetBackground() && next.MaterialType == ef::RendererMaterialType::BackDistortion)
      return false;
    if (shader.ShaderType != common::RendererShaderType::Unlit) {
      error = tr("Advanced particle rendering needs the full effect renderer.");
      return false;
    }
    Image image;
    if (auto* texture = shader.Textures[0].Get()) {
      auto* source = dynamic_cast<EffectTexture*>(texture);
      if (!source) {
        error = tr("Invalid particle texture.");
        return false;
      }
      image = source->image.withFilter(shader.TextureFilterTypes[0] == ef::TextureFilterType::Nearest ? render::TextureFilter::Nearest : render::TextureFilter::Linear);
    }
    state.Collector = shader;
    const auto blend = particleBlend(next.AlphaBlend);
    if (!blend) {
      error = tr("Unsupported particle blend mode.");
      return false;
    }
    groups.push_back({vertices.size(), std::move(image), *blend, culling});
    return true;
  }
  void EndRenderingAndRenderingIfRequired() {}
  int32_t GetSquareMaxCount() const override { return 4096; }
  ef::SpriteRendererRef CreateSpriteRenderer() override { return ef::MakeRefPtr<common::SpriteRendererBase<Backend, false>>(this); }
  ef::RingRendererRef CreateRingRenderer() override { return ef::MakeRefPtr<common::RingRendererBase<Backend, false>>(this); }
  ef::RibbonRendererRef CreateRibbonRenderer() override { return ef::MakeRefPtr<common::RibbonRendererBase<Backend, false>>(this); }
  ef::TrackRendererRef CreateTrackRenderer() override { return ef::MakeRefPtr<common::TrackRendererBase<Backend, false>>(this); }

  class Models final : public ef::ModelRenderer {
  public:
    explicit Models(Backend& backend)
    : m_backend(backend) {}

    void Rendering(const NodeParameter& node, const InstanceParameter& particle, void*) override {
      if (!m_backend.error.empty())
        return;
      if (node.IsExternalMode || node.IsProceduralMode || node.EnableFalloff || node.EnableViewOffset || node.RenderingTransform.IsEnabled || node.RenderingCoordinateTransform.IsEnabled ||
          !node.BasicParameterPtr) {
        m_backend.error = tr("This model needs the full effect renderer.");
        return;
      }
      if (node.ModelIndex < 0 || node.ModelIndex >= node.EffectPointer->GetModelCount()) {
        m_backend.error = tr("Invalid particle model.");
        return;
      }
      const auto model = node.EffectPointer->GetModel(node.ModelIndex);
      if (!model || model->GetFrameCount() < 1 || particle.Time < 0) {
        m_backend.error = tr("Invalid particle model.");
        return;
      }
      const int frame = particle.Time % model->GetFrameCount();
      const int count = model->GetFaceCount(frame);
      if (count < 0 || size_t(count) > vertexLimit / 4) {
        m_backend.error = tr("Particle geometry exceeds the preview limit.");
        return;
      }

      common::StandardRendererState material{};
      material.MaterialType = node.BasicParameterPtr->MaterialType;
      material.CopyMaterialFromParameterToState(&m_backend, node.EffectPointer, node.BasicParameterPtr);
      if (!m_backend.beginGroup(material, node.Culling))
        return;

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
      if (vertexCount <= 0 || size_t(vertexCount) > vertexLimit) {
        m_backend.error = tr("Invalid particle model.");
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
      // Model UVs can scroll across a repeat boundary. Split at integer
      // seams before wrapping so each triangle samples a continuous region.
      const auto repeat = material.Collector.TextureWrapTypes[0] == ef::TextureWrapType::Repeat;
      const auto* faces = model->GetFaces(frame);
      for (int i = 0; i < count; ++i) {
        const auto& face = faces[i].Indexes;
        for (int index : face) {
          if (index < 0 || index >= vertexCount) {
            m_backend.error = tr("Invalid particle model.");
            return;
          }
        }
        if (!emitFace(m_transformed[face[0]], m_transformed[face[1]], m_transformed[face[2]], repeat)) {
          m_backend.error = tr("Particle model exceeds the preview geometry or texture limits.");
          return;
        }
      }
    }

  private:
    bool emitFace(const Vertex& a, const Vertex& b, const Vertex& c, bool repeat) {
      int lo[2]{};
      int hi[2]{};
      for (int axis = 0; axis < 2; ++axis) {
        const float low = std::min({a.UV[axis], b.UV[axis], c.UV[axis]});
        const float high = std::max({a.UV[axis], b.UV[axis], c.UV[axis]});
        if (!(low >= -65536 && high <= 65536 && high - low <= 16))
          return false;
        if (repeat) {
          lo[axis] = int(std::floor(low));
          hi[axis] = std::max(lo[axis], int(std::ceil(high)) - 1);
        }
      }
      for (int y = lo[1]; y <= hi[1]; ++y) {
        for (int x = lo[0]; x <= hi[0]; ++x) {
          Polygon piece{{a, b, c}};
          if (lo[0] != hi[0]) {
            piece.clip([&](const Vertex& v) { return v.UV[0] - x; });
            piece.clip([&](const Vertex& v) { return x + 1 - v.UV[0]; });
          }
          if (lo[1] != hi[1]) {
            piece.clip([&](const Vertex& v) { return v.UV[1] - y; });
            piece.clip([&](const Vertex& v) { return y + 1 - v.UV[1]; });
          }
          for (int i = 0; i < piece.count; ++i) {
            piece.points[i].UV[0] -= x;
            piece.points[i].UV[1] -= y;
          }
          auto& output = m_backend.vertices;
          for (int i = 2; i < piece.count; ++i) {
            if (output.size() + 4 > vertexLimit)
              return false;
            // Repeat the final corner so the quad's second triangle is empty.
            output.push_back(piece.points[0]);
            output.push_back(piece.points[i - 1]);
            output.push_back(piece.points[i]);
            output.push_back(piece.points[i]);
          }
        }
      }
      return true;
    }
    Backend& m_backend;
    std::vector<common::SimpleVertex> m_transformed;
  };
  ef::ModelRendererRef CreateModelRenderer() override { return ef::MakeRefPtr<Models>(*this); }
  // Glacier owns the GPU resources, render passes and device lifecycle.
  ef::TextureLoaderRef CreateTextureLoader(ef::FileInterfaceRef) override { return {}; }
  ef::MaterialLoaderRef CreateMaterialLoader(ef::FileInterfaceRef) override { return {}; }
  ef::ModelLoaderRef CreateModelLoader(ef::FileInterfaceRef files) override { return common::CreateModelLoader(nullptr, files); }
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
    if (p.MaterialType == ef::RendererMaterialType::BackDistortion && !m_backend->GetBackground())
      break;
    // With depth testing disabled, OpenGL never writes depth even if ZWrite is set.
    if (p.MaterialType != ef::RendererMaterialType::Default || p.Distortion || p.SoftParticleDistanceFar != 0 || p.SoftParticleDistanceNear != 0 || (p.ZWrite && p.ZTest) || p.EmissiveScaling != 1) {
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
    m_error = tr("Unsupported particle geometry.");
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
  const auto resourcePath = [&file](const char16_t* path) -> fs::path {
    if (!path)
      return {};
    auto name = fs::path(path).generic_string();
    std::ranges::replace(name, '\\', '/');
    const auto relative = fs::path(name).lexically_normal();
    if (relative.is_absolute() || relative.has_root_name() || relative.empty() || *relative.begin() == "..")
      return {};
    return file.parent_path() / relative;
  };
  if (effect->GetModelCount() > 0) {
    const auto loader = m_backend->CreateModelLoader(nullptr);
    for (int i = 0; i < effect->GetModelCount(); ++i) {
      const auto path = resourcePath(effect->GetModelPath(i));
      const auto model = path.empty() ? ef::ModelRef{} : loader->Load(path.u16string().c_str());
      if (!model || model->GetFrameCount() <= 0) {
        m_error = trFormat("Could not load particle model {}.", path.filename().string());
        return false;
      }
      effect->SetModel(i, model);
    }
  }
  for (int i = 0; i < effect->GetColorImageCount(); ++i) {
    const auto path = resourcePath(effect->GetColorImagePath(i));
    if (path.empty()) {
      m_error = tr("Invalid effect texture path.");
      return false;
    }
    auto image = Image::loadPNG(path.string());
    if (image.isNull()) {
      m_error = trFormat("Could not load particle texture {}.", path.filename().string());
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
    constexpr int indices[][3] = {{0, 1, 3}, {0, 3, 2}};
    const float end = std::min(high, farDepth);
    for (float start = std::max(low, nearDepth); start < end;) {
      const float stop = std::min(end, start * maxDepthRatio);
      for (const auto& triangle : indices) {
        Polygon piece{{vertices[triangle[0]], vertices[triangle[1]], vertices[triangle[2]]}};
        piece.clip([&](const Vertex& v) { return w(v) - start; });
        piece.clip([&](const Vertex& v) { return stop - w(v); });
        const auto& polygon = piece.points;
        const int count = piece.count;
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
      // Screen Y increases downwards, so a negative area is front-facing.
      if (group.culling != ef::CullingType::Double) {
        const auto& a = quad[0].position;
        const auto& b = quad[1].position;
        const auto& c = quad[2].position;
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (area == 0 || (area < 0) == (group.culling == ef::CullingType::Front))
          return true;
      }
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
