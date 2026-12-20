#pragma once

#include "Editor/Picker/AudioPicker.hpp"
#include "glacier/Glacier.hpp"
#include <nlohmann/json.hpp>

namespace editor {
class MoveRouteDialog final : public glacier::Dialog {
public:
  MoveRouteDialog();
  void open(const nlohmann::ordered_json& route);
  [[nodiscard]] const nlohmann::ordered_json& route() const { return m_route; }
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void translate();
  void refresh(int row);
  void select(int row);
  void updateRow();
  void move(int offset);
  void updateButtons();

  nlohmann::ordered_json m_route;
  nlohmann::ordered_json m_baseline;
  glacier::ListWidget* m_commands{};
  glacier::ListWidget* m_choices{};
  glacier::ScriptEditor* m_parameters{};
  std::array<glacier::SpinBox*, 2> m_numbers{};
  std::array<glacier::Label*, 2> m_labels{};
  glacier::PushButton* m_audio{};
  AudioPicker m_picker;
  int m_code{};
  glacier::Label* m_routeLabel{};
  glacier::Label* m_choiceLabel{};
  glacier::Label* m_parameterLabel{};
  glacier::PushButton* m_up{};
  glacier::PushButton* m_down{};
  glacier::PushButton* m_delete{};
  glacier::PushButton* m_insert{};
  std::array<glacier::CheckBox*, 3> m_flags{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Vec2 m_pointer{};
  bool m_loading{};
  glacier::ScopedConnection m_translationChange;
};
} // namespace editor
