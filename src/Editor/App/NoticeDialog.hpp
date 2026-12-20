#pragma once

#include "glacier/Glacier.hpp"
#include <functional>

namespace editor {
class NoticeDialog final : public glacier::Dialog {
public:
  NoticeDialog();
  void show(std::string title, std::string summary, std::string detail, std::function<void()> confirm = {}, glacier::Image icon = {});
  void askToEnableExtensions(std::function<void()> enable);
  void askToMerge(std::string file, std::function<void()> current, std::function<void()> previous);
  bool exec(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  void askToRecover(std::string file, std::function<void()> recover, std::function<void()> discard);
  void askToSave(std::string project, std::function<void()> save, std::function<void()> discard);
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  std::function<void()> m_confirm;
  glacier::Image m_icon;
  glacier::JsonLayout* m_form;
  glacier::PushButton* m_ok;
  glacier::PushButton* m_cancel;
  glacier::PushButton* m_discard;
  std::function<void()> m_onDiscard;
  glacier::DialogButtonBox m_footer;
};
} // namespace editor
