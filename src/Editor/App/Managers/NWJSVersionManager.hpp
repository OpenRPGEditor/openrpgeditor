#ifndef ORE_NWJS_VERSION_MANAGER_HPP
#define ORE_NWJS_VERSION_MANAGER_HPP

#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadView.hpp"
#include "Editor/App/Managers/NWJSRuntime.hpp"

#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace editor {
class NWJSVersionManager final : public glacier::Dialog {
public:
  explicit NWJSVersionManager(DownloadManager& manager);
  bool open(std::string_view saved, bool canPlay = false, const NWJSRuntime::Sources* sources = nullptr);
  void layout(glacier::Rect area);
  void poll();
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  // An empty selection restores ORE_NWJS / PATH resolution.
  glacier::Signal<std::string> selected;
  glacier::Signal<> playRequested;

private:
  void placeControls();
  void rescan();
  void refresh(std::string path, bool automatic);
  void choose(int index);
  void custom();
  void validate();
  void submit(bool play);

  DownloadManager* m_manager;
  DownloadView* m_downloads{};
  glacier::JsonLayout* m_form{};
  glacier::ComboBox* m_choice{};
  glacier::LineEdit* m_path{};
  glacier::MultiLineLabel* m_status{};
  glacier::Widget* m_pane{};
  glacier::Widget* m_footer{};
  glacier::PushButton* m_play{};
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::DialogButtonBox m_box;
  glacier::FileDialog m_picker;
  NWJSRuntime::Sources m_sources;
  std::vector<NWJSRuntime::Installation> m_installs;
  std::uint64_t m_installed{};
  bool m_ready{};
  bool m_canPlay{};
  bool m_loading{};
  bool m_pick{};
  bool m_rtl{};
};
} // namespace editor

#endif
