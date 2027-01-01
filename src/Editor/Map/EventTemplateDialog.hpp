#pragma once

#include "Database/Globals.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"

#include <functional>
#include <string>

namespace glacier {
class JsonLayout;
class Label;
class MultiLineLabel;
class LineEdit;
class PushButton;
class SpinBox;
} // namespace glacier

namespace editor {
class EventTemplateDialog final : public glacier::Dialog {
public:
  struct Properties {
    int slot{};
    std::string name;
    std::string note;
    Direction direction{Direction::Down};
  };

  using Insert = std::function<std::string(Properties)>;
  EventTemplateDialog();
  [[nodiscard]] bool open(Properties defaults, int maximum, Insert insert);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void layoutForm(glacier::Rect viewport);
  void face(Direction direction);
  void confirm();

  glacier::JsonLayout* m_form{};
  glacier::SpinBox* m_slot{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_note{};
  glacier::Label* m_direction{};
  glacier::MultiLineLabel* m_status{};
  glacier::Widget* m_footer{};
  glacier::PushButton* m_ok{};
  glacier::PushButton* m_cancel{};
  glacier::DialogButtonBox m_box;
  Insert m_insert;
  Direction m_facing{Direction::Down};
  bool m_ready{};
};
} // namespace editor
