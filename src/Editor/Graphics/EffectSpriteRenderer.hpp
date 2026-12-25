#pragma once

#include "glacier/render/Renderer.hpp"
#include <Effekseer.h>
#include <filesystem>

namespace editor {
struct EffectAnimation;

// Keep the adapter alive until after the manager releases its node renderers.
class EffectSpriteRenderer final {
public:
  explicit EffectSpriteRenderer(Effekseer::Manager& manager);
  ~EffectSpriteRenderer();
  bool load(const Effekseer::EffectRef& effect, const std::filesystem::path& file);
  bool draw(glacier::render::Renderer& renderer, Effekseer::Manager& manager, const EffectAnimation& animation);

  const std::string& error() const {
    return m_error;
  }

private:
  class Backend;
  bool supported(Effekseer::EffectNode& node);
  std::string m_error;
  Effekseer::RefPtr<Backend> m_backend;
};
} // namespace editor
