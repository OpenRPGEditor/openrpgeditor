#ifndef ORE_ANIMATION_PREVIEW_HPP
#define ORE_ANIMATION_PREVIEW_HPP

#include "Editor/Graphics/EffectLifetime.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <filesystem>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string_view>

namespace editor {
class AnimationTimeline;

// One preview per animation editor. The timeline owns the playback clock.
class AnimationPreview final : public glacier::Widget {
public:
  explicit AnimationPreview(AnimationTimeline& timeline);
  ~AnimationPreview() override;
  AnimationPreview(const AnimationPreview&) = delete;
  AnimationPreview& operator=(const AnimationPreview&) = delete;
  AnimationPreview(AnimationPreview&&) = delete;
  AnimationPreview& operator=(AnimationPreview&&) = delete;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "AnimationPreview";
  }

  void setRecord(const std::filesystem::path& project, const nlohmann::ordered_json& record);
  bool handle(const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  void clear();
  void playSounds(int first, int last);
  void stopSounds();
  [[nodiscard]] bool playingSounds() const;
  [[nodiscard]] bool ready() const noexcept;
  [[nodiscard]] EffectLifetime effectLifetime() const noexcept;

  [[nodiscard]] int effectFrames() const noexcept {
    return effectLifetime().frames;
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void updatePlayback();
  struct State;
  std::unique_ptr<State> m_state;
  AnimationTimeline* m_timeline;
  glacier::ScopedConnection m_tracks;
};
} // namespace editor

#endif
