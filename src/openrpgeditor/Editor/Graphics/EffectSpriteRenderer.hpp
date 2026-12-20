#pragma once

#include "glacier/render/Renderer.hpp"
#include <Effekseer.h>
#include <filesystem>

namespace editor {
struct EffectAnimation;

// Effekseer owns simulation. One callback per particle contributes a projected
// quad to this frame. Submit only once every node has passed validation.
class EffectSpriteRenderer final : public Effekseer::SpriteRenderer {
public:
  bool load(const Effekseer::EffectRef& effect, const std::filesystem::path& file);
  bool draw(glacier::render::Renderer& renderer, Effekseer::Manager& manager, const EffectAnimation& animation);
  void Rendering(const NodeParameter& node, const InstanceParameter& particle, void*) override;
  const std::string& error() const { return m_error; }

private:
  struct Sprite {
    std::array<glacier::render::Vertex2D, 4> vertices;
    glacier::Image image;
    glacier::render::BlendMode blend{};
  };
  bool supported(Effekseer::EffectNode& node);
  std::vector<glacier::Image> m_images;
  std::vector<Sprite> m_sprites;
  std::string m_error;
  glacier::Vec2 m_scale;
  glacier::Vec2 m_center;
  float m_height{};
};
} // namespace editor
