#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include <functional>
#include <string>
#include <string_view>

namespace editor {
class ExitOverlay;

class NoticeDialog final : public glacier::Dialog {
public:
  NoticeDialog();
  void showAbout(glacier::Image icon);
  void show(std::string title, std::string summary, std::string detail, std::function<void()> confirm = {}, glacier::Image icon = {}, std::string confirmText = {});
  void askToResetPage(int pageNumber, std::function<void()> reset);
  void askToPlayTest(std::string_view project, std::string_view runtime, std::function<void()> launch);
  void askToTestBattle(int troopId, std::string_view runtime, std::function<void()> launch);
  void askToEnableExtensions(std::function<void()> enable);
  bool exec(glacier::render::Renderer& renderer, const glacier::Theme& theme, ExitOverlay* exit = nullptr);
  void askToRecover(std::string file, std::function<void()> recover, std::function<void()> discard);
  void askToSave(std::string project, std::function<void()> save, std::function<void()> discard, bool warnDrafts = false);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  void fallback();
  std::function<void()> m_confirm;
  glacier::Image m_icon;
  glacier::Widget* m_frame{};
  glacier::Widget* m_iconSlot{};
  glacier::Widget* m_buttonRow{};
  glacier::MultiLineLabel* m_summary{};
  glacier::MultiLineLabel* m_detail{};
  glacier::TabWidget* m_documents{};
  glacier::MultiLineLabel* m_disclaimer{};
  glacier::MultiLineLabel* m_license{};
  glacier::PushButton* m_ok{};
  glacier::PushButton* m_cancel{};
  glacier::PushButton* m_discard{};
  std::function<void()> m_onDiscard;
  glacier::DialogButtonBox m_footer;
};
} // namespace editor
