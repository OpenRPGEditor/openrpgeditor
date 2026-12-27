#ifndef ORE_DOWNLOAD_DIALOG_HPP
#define ORE_DOWNLOAD_DIALOG_HPP

#include "Editor/App/Managers/DownloadManager.hpp"
#include "Editor/App/Managers/DownloadView.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"

namespace editor {
class DownloadDialog final : public glacier::Dialog {
public:
  explicit DownloadDialog(DownloadManager& manager);
  bool open();
  void poll();
  void layout(glacier::Rect area);
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  DownloadView* m_view{};
};
} // namespace editor

#endif
