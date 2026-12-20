#pragma once

#include "glacier/Glacier.hpp"
#include <functional>

namespace editor {
class NoticeDialog final : public glacier::Dialog {
public:
  NoticeDialog();
  void show(std::string title, std::string summary, std::string detail, std::function<void()> confirm = {});
  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  std::function<void()> m_confirm;
  glacier::JsonLayout* m_form;
  glacier::PushButton* m_ok;
  glacier::PushButton* m_cancel;
  glacier::DialogButtonBox m_footer;
};
} // namespace editor
