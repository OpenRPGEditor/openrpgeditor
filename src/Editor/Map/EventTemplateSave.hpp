#pragma once

#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace glacier {
class JsonLayout;
class MultiLineLabel;
class LineEdit;
class PushButton;
class Widget;
} // namespace glacier

namespace editor {
// Selecting a slot only suggests a name. Commit the snapshot once, after confirmation.
class EventTemplateSave final : public glacier::Dialog {
public:
  EventTemplateSave();
  [[nodiscard]] bool open(EventExtensions::TemplateTarget target, const nlohmann::ordered_json& event, bool grouped);
  [[nodiscard]] bool active() const;
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void layoutForm(glacier::Rect viewport);
  void confirm();

  ObjectPicker m_picker;
  std::function<std::string(int, std::string_view)> m_save;
  glacier::JsonLayout* m_form{};
  glacier::LineEdit* m_name{};
  glacier::MultiLineLabel* m_status{};
  glacier::Widget* m_footer{};
  glacier::PushButton* m_ok{};
  glacier::PushButton* m_cancel{};
  glacier::DialogButtonBox m_buttons;
  bool m_ready{};
};
} // namespace editor
