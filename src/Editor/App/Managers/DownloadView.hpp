#ifndef ORE_DOWNLOAD_VIEW_HPP
#define ORE_DOWNLOAD_VIEW_HPP

#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadTransport.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace editor {
class DownloadView final : public glacier::Widget {
public:
  explicit DownloadView(DownloadManager& manager, bool standalone = false);

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  void setGeometry(const glacier::Rect& bounds) override;
  void poll();
  void resetInput();
  void dispatch(const glacier::render::InputEvent& event);
  // A containing form owns Tab order and ordinary button releases.
  bool intercept(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Widget& host);
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  glacier::Signal<> closeRequested;

private:
  [[nodiscard]] download::Package package() const;
  void updateArchitectures();
  void updateCatalog();
  void updateRequest();
  void enqueue();
  void updateRows();
  void selection();
  DownloadManager* m_manager;
  glacier::JsonLayout* m_form{};
  glacier::LineEdit* m_version{};
  glacier::ComboBox* m_platform{};
  glacier::ComboBox* m_arch{};
  glacier::ComboBox* m_edition{};
  glacier::PushButton* m_check{};
  glacier::ComboBox* m_releases{};
  glacier::Label* m_hint{};
  glacier::PushButton* m_start{};
  glacier::TableView* m_table{};
  glacier::ProgressBar* m_progress{};
  glacier::MultiLineLabel* m_status{};
  glacier::PushButton* m_cancel{};
  glacier::PushButton* m_retry{};
  glacier::PushButton* m_remove{};
  std::vector<download::Architecture> m_architectures;
  std::vector<std::string> m_versions;
  std::vector<DownloadManager::Id> m_ids;
  DownloadManager::Id m_selected{};
  std::uint64_t m_revision{};
  std::uint64_t m_catalogRevision{};
  glacier::Vec2 m_pointer{};
  bool m_ready{};
  bool m_updating{};
  bool m_syncing{};
};
} // namespace editor

#endif
