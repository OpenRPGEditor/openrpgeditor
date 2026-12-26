#ifndef ORE_EFFECT_SPRITE_RENDERER_HPP
#define ORE_EFFECT_SPRITE_RENDERER_HPP

#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include <Effekseer/Effekseer.Base.Pre.h>
#include <Effekseer/Effekseer.Effect.h>
#include <Effekseer/Effekseer.Manager.h>
#include <filesystem>
#include <string>

namespace editor {
struct EffectAnimation;

// Keep the adapter alive until after the manager releases its node renderers.
class EffectSpriteRenderer final {
public:
  explicit EffectSpriteRenderer(Effekseer::Manager& manager);
  ~EffectSpriteRenderer();
  EffectSpriteRenderer(const EffectSpriteRenderer&) = delete;
  EffectSpriteRenderer& operator=(const EffectSpriteRenderer&) = delete;
  EffectSpriteRenderer(EffectSpriteRenderer&&) = delete;
  EffectSpriteRenderer& operator=(EffectSpriteRenderer&&) = delete;

  bool load(const Effekseer::EffectRef& effect, const std::filesystem::path& file);
  bool draw(glacier::render::Renderer& renderer, Effekseer::Manager& manager, const EffectAnimation& animation);

  bool drawIn(glacier::render::Renderer& renderer, Effekseer::Manager& manager, const EffectAnimation& animation, glacier::Rect viewport, float gameHeight, float anchorY);

  [[nodiscard]] const std::string& error() const {
    return m_error;
  }

private:
  class Backend;
  bool supported(Effekseer::EffectNode& node);
  bool drawProjected(glacier::render::Renderer& renderer, Effekseer::Manager& manager, glacier::Vec2 center, glacier::Vec2 scale, float perspective, float verticalAxis);
  std::string m_error;
  Effekseer::RefPtr<Backend> m_backend;
};
} // namespace editor

#endif
