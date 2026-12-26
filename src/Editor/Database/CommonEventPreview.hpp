#ifndef ORE_EDITOR_DATABASE_COMMON_EVENT_PREVIEW_HPP
#define ORE_EDITOR_DATABASE_COMMON_EVENT_PREVIEW_HPP

#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/CommonEventPlayback.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/views/TableView.hpp"

#include <chrono>
#include <functional>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
class CheckBox;
class JsonLayout;
class Label;
class PushButton;
class Slider;
class SpinBox;
} // namespace glacier

namespace editor {
class CommonEventPreview final : public glacier::Dialog {
public:
  using Names = std::map<int, std::string>;
  using Loader = std::function<glacier::Image(std::string_view)>;
  CommonEventPreview();
  bool open(const nlohmann::ordered_json& list, const Names& switches, const Names& variables, Loader load);
  void layout(glacier::Rect viewport);
  void handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Input {
    int id;
    bool variable;
  };

  using Clock = std::chrono::steady_clock;
  void populate(const Names& switches, const Names& variables);
  void selectInput(int row);
  void setInput(bool variable, int value);
  void play(bool active);
  void seek(int frame);
  void updatePicture();
  void advance();

  CommonEventPlayback m_playback;
  std::vector<Input> m_inputs;
  Loader m_load;
  glacier::Image m_image;
  glacier::Rect m_viewport;
  glacier::JsonLayout* m_form{};
  glacier::PushButton* m_play{};
  glacier::PushButton* m_restart{};
  glacier::CheckBox* m_fast{};
  glacier::CheckBox* m_test{};
  glacier::Widget* m_picture{};
  glacier::Widget* m_panel{};
  glacier::TableView* m_table{};
  glacier::CheckBox* m_enabled{};
  glacier::SpinBox* m_number{};
  glacier::Widget* m_timeline{};
  glacier::PushButton* m_previous{};
  glacier::Slider* m_frame{};
  glacier::PushButton* m_next{};
  glacier::Label* m_status{};
  glacier::Label* m_limitations{};
  glacier::Widget* m_footer{};
  glacier::DialogButtonBox m_box;
  glacier::DialogButtonBox::Buttons m_buttons{};
  ViewPointer m_pointer;
  Clock::time_point m_last;
  double m_fraction{};
  int m_shown{-1};
  bool m_syncing{};
  bool m_playing{};
  bool m_ready{};
};
} // namespace editor

#endif
