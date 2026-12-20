#include "Editor/Graphics/EffectSpriteRenderer.hpp"
#include "Editor/Graphics/EffectAnimation.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cmath>
#include <EffekseerRendererCommon/EffekseerRenderer.CommonUtils.h>

namespace editor {
namespace {
using namespace glacier;
namespace ef = Effekseer;
namespace fs = std::filesystem;
} // namespace

bool EffectSpriteRenderer::supported(ef::EffectNode& node) {
  using enum ef::EffectNodeType;
  switch (node.GetType()) {
  case Root:
  case NoneType:
    break;
  case Sprite: {
    const auto p = node.GetBasicRenderParameter();
    if (p.MaterialType != ef::RendererMaterialType::Default || p.Distortion || p.SoftParticleDistanceFar != 0 || p.SoftParticleDistanceNear != 0 || p.ZWrite || p.EmissiveScaling != 1) {
      m_error = tr("This material needs the full effect renderer.");
      return false;
    }
    if (p.AlphaBlend != ef::AlphaBlendType::Add && p.AlphaBlend != ef::AlphaBlendType::Blend) {
      m_error = tr("Only normal and additive particle blending are supported.");
      return false;
    }
    break;
  }
  default:
    m_error = tr("Models, rings, ribbons and tracks need the full effect renderer.");
    return false;
  }
  for (int i = 0; i < node.GetChildrenCount(); ++i)
    if (!supported(*node.GetChild(i)))
      return false;
  return true;
}

bool EffectSpriteRenderer::load(const ef::EffectRef& effect, const fs::path& file) {
  m_images.clear();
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
    m_images.push_back(std::move(image));
  }
  return true;
}

bool EffectSpriteRenderer::draw(render::Renderer& renderer, ef::Manager& manager, const EffectAnimation& animation) {
  const auto& metrics = renderer.window().displayMetrics();
  if (!metrics.pixelWidth || !metrics.pixelHeight)
    return true;
  m_height = float(metrics.pixelHeight);
  m_scale = metrics.effectiveRenderScale();
  m_center = {float(metrics.pixelWidth / 2) + animation.offsetX, float(metrics.pixelHeight / 2) - animation.offsetY};
  m_sprites.clear();
  manager.Draw();
  if (!m_error.empty())
    return false;
  for (const auto& sprite : m_sprites)
    if (!renderer.drawImageQuad(sprite.vertices, sprite.image, sprite.blend)) {
      m_error = tr("Could not submit the particle image.");
      return false;
    }
  return true;
}

void EffectSpriteRenderer::Rendering(const NodeParameter& node, const InstanceParameter& particle, void*) {
  if (!m_error.empty())
    return;
  const auto* p = node.BasicParameterPtr;
  if (!p || p->GetIsRenderedWithAdvancedRenderer() || node.EnableViewOffset || node.RenderingTransform.IsEnabled || node.RenderingCoordinateTransform.IsEnabled || node.ZSort != ef::ZSortType::None) {
    m_error = tr("Advanced particle rendering needs the full effect renderer.");
    return;
  }
  const auto uv = particle.UV;
  if (!(uv.X >= 0 && uv.Y >= 0 && uv.Width >= 0 && uv.Height >= 0 && uv.X + uv.Width <= 1 && uv.Y + uv.Height <= 1)) {
    m_error = tr("Repeated or mirrored particle UVs need the full effect renderer.");
    return;
  }
  auto& sprite = m_sprites.emplace_back();
  sprite.blend = p->AlphaBlend == ef::AlphaBlendType::Add ? render::BlendMode::Additive : render::BlendMode::AlphaBlend;
  const auto texture = p->TextureIndexes[0];
  if (texture >= 0) {
    if (texture >= int(m_images.size())) {
      m_error = tr("Invalid particle texture index.");
      return;
    }
    sprite.image = m_images[texture].withFilter(p->TextureFilters[0] == ef::TextureFilterType::Nearest ? render::TextureFilter::Nearest : render::TextureFilter::Linear);
  }

  using ef::SIMD::Vec3f;
  const Vec3f front{0, 0, 1};
  const Vec3f camera{0, 0, 10};
  auto transform = particle.SRTMatrix43;
  Vec3f scale{1, 1, 1};
  if (node.Billboard != ef::BillboardType::Fixed) {
    Vec3f right, normal;
    EffekseerRenderer::CalcBillboard(node.Billboard, transform, scale, right, normal, particle.SRTMatrix43, front, particle.Direction);
    EffekseerRenderer::ApplyDepthParameters(transform, front, camera, scale, node.DepthParameterPtr, node.IsRightHand);
  } else {
    EffekseerRenderer::ApplyDepthParameters(transform, front, camera, node.DepthParameterPtr, node.IsRightHand);
  }

  // Effekseer orders the lower pair before the upper pair. Glacier walks the perimeter.
  constexpr int corners[] = {0, 1, 3, 2};
  int clipped = 0;
  for (int i = 0; i < 4; ++i) {
    const int j = corners[i];
    const auto& local = particle.Positions[j];
    const auto pos = Vec3f::Transform({local.GetX() * scale.GetX(), local.GetY() * scale.GetY(), 0}, transform);
    // Reduce MZ's camera at z=10 and square 4096px viewport to logical coordinates.
    const float w = 1 + (10 - pos.GetZ()) * 4096 / m_height;
    if (std::abs(pos.GetZ() - 10) > w) {
      ++clipped;
      continue;
    }
    const auto& color = particle.Colors[j];
    auto& v = sprite.vertices[i];
    v.position = {(m_center.x + 2048 * pos.GetX() / w) / m_scale.x, (m_center.y + 2048 * pos.GetY() / w) / m_scale.y};
    v.uv = {uv.X + ((j & 1) ? uv.Width : 0), uv.Y + (j < 2 ? uv.Height : 0)};
    v.colorABGR = uint32_t(color.R) | (uint32_t(color.G) << 8) | (uint32_t(color.B) << 16) | (uint32_t(color.A) << 24);
  }
  // An entire billboard beyond the depth interval is invisible. Only a quad
  // straddling the near plane requires perspective clipping.
  if (clipped == 4)
    m_sprites.pop_back();
  else if (clipped)
    m_error = tr("Particles crossing the camera require clipping by the full renderer.");
}
} // namespace editor
