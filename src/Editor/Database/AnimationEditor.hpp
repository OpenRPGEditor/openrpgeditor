#ifndef ORE_ANIMATION_EDITOR_HPP
#define ORE_ANIMATION_EDITOR_HPP

#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace editor {
class DatabasePages;

class AnimationEditor final : public glacier::Widget {
public:
  explicit AnimationEditor(DatabasePages& pages);
  AnimationEditor(const AnimationEditor&) = delete;
  AnimationEditor(AnimationEditor&&) = delete;
  AnimationEditor& operator=(const AnimationEditor&) = delete;
  AnimationEditor& operator=(AnimationEditor&&) = delete;
  ~AnimationEditor() override;

  [[nodiscard]] bool ready() const;
  void setRecord(std::string path);
  void setGeometry(const glacier::Rect& bounds) override;
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  [[nodiscard]] glacier::Rect previewRect() const;

  [[nodiscard]] glacier::Dialog* activeDialog() const;
  [[nodiscard]] bool editingOverlay() const;
  void closeOverlay();
  void chooseSound(int index, const nlohmann::ordered_json& cue);
  void pollPopups();
  void renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);

  glacier::Signal<> previewChanged;

private:
  struct Impl;
  std::unique_ptr<Impl> m_state;
};
} // namespace editor

#endif
