#ifndef ORE_EVENT_LOCALE_DIALOG_HPP
#define ORE_EVENT_LOCALE_DIALOG_HPP

#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace glacier {
class JsonLayout;
class Label;
class PushButton;
class TextEdit;
} // namespace glacier

namespace editor {
class EventLocaleDialog final : public glacier::Dialog {
public:
  // A nonempty error keeps the input available for correction.
  using Insert = std::function<std::string(std::string_view)>;
  EventLocaleDialog();
  [[nodiscard]] bool open(std::optional<std::size_t> required, Insert insert);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void layoutForm(glacier::Rect viewport);
  void validate();
  void confirm();
  Insert m_insert;
  std::optional<std::size_t> m_required;
  glacier::JsonLayout* m_form{};
  glacier::Label* m_status{};
  glacier::TextEdit* m_keys{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox m_box;
  glacier::PushButton* m_ok{};
  glacier::PushButton* m_cancel{};
  float m_footerHeight{};
  bool m_ready{};
};
} // namespace editor

#endif
