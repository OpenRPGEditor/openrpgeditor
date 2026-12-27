#ifndef ORE_SCRIPT_PREVIEW_DIALOG_HPP
#define ORE_SCRIPT_PREVIEW_DIALOG_HPP

#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"

namespace glacier {
class CheckBox;
class JsonLayout;
class MultiLineLabel;
struct Theme;
class TreeView;

namespace render {
struct InputEvent;
class Renderer;
} // namespace render
} // namespace glacier

namespace editor {

// A result viewer. Showing, inspecting or repainting a snapshot never runs code.
class ScriptPreviewDialog final : public glacier::Dialog {
public:
  ScriptPreviewDialog();

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  [[nodiscard]] bool show(ScriptPreview::Result result, ScriptPreview::Version version, int width, int height);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<int, int> locationRequested;

private:
  void layoutForm(glacier::Rect viewport);
  void populateState();

  ScriptPreview::Result m_result;
  int m_width{};
  int m_height{};
  bool m_ready{};
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_stage{};
  glacier::TreeView* m_state{};
  glacier::MultiLineLabel* m_console{};
  glacier::Widget* m_consoleGroup{};
  glacier::Widget* m_footer{};
  glacier::CheckBox* m_inspect{};
  glacier::PushButton* m_location{};
  glacier::PushButton* m_close{};
  glacier::DialogButtonBox m_buttons;
};
} // namespace editor

#endif
