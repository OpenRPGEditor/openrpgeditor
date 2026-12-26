#ifndef ORE_EDITOR_PROJECT_NEW_PROJECT_DIALOG_HPP
#define ORE_EDITOR_PROJECT_NEW_PROJECT_DIALOG_HPP

#include "Database/ProjectFiles.hpp"
#include "glacier/core/Settings.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace editor {
class SteamResolver;

class NewProjectDialog final : public glacier::Dialog {
public:
  NewProjectDialog();
  bool open(const glacier::Settings& settings, const SteamResolver* steam = nullptr, bool allowMissing = false);
  void layout(glacier::Rect area);
  void poll();
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  [[nodiscard]] bool busy() const {
    return m_worker.joinable();
  }

  [[nodiscard]] const std::filesystem::path& selectedPath() const {
    return m_selected;
  }

  void remember(glacier::Settings& settings) const;

private:
  enum class Picker : std::uint8_t {
    None,
    Location,
    Maker,
  };

  struct Engine {
    std::filesystem::path maker;
    int version{-1};
    bool chosen{};
    bool copy{true};
  };

  void placeControls();
  void suggest();
  void selectMaker(bool mz);
  void picked();
  void validate();
  void submit();
  void cancel();
  void setBusy(bool active);

  glacier::JsonLayout* m_form{};
  glacier::Widget* m_body{};
  glacier::RadioButton* m_mv{};
  glacier::RadioButton* m_mz{};
  glacier::PushButton* m_find{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_title{};
  glacier::LineEdit* m_location{};
  glacier::PushButton* m_choose{};
  glacier::CheckBox* m_copy{};
  glacier::CheckBox* m_extensions{};
  glacier::Widget* m_initialRow{};
  glacier::ComboBox* m_initial{};
  glacier::MultiLineLabel* m_status{};
  glacier::Widget* m_footer{};
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::DialogButtonBox m_box;
  glacier::FileDialog m_picker;
  Picker m_pick{};
  bool m_ready{};
  bool m_loading{};
  bool m_autoName{};
  bool m_autoTitle{};
  bool m_allowMissing{};
  bool m_installed{};
  bool m_developer{};
  bool m_rtl{};
  std::array<Engine, 2> m_engines;
  std::filesystem::path m_example;
  std::vector<ProjectFiles::InitialData> m_choices;
  ProjectFiles::InitialData m_choice{};
  std::string m_locale;
  std::filesystem::path m_selected;
  // The worker owns this result until poll() joins it. Stop and join before
  // destroying any of the captured members if the application exits mid-copy.
  std::optional<std::filesystem::path> m_result;
  std::atomic_bool m_done;
  std::jthread m_worker;
};
} // namespace editor

#endif
