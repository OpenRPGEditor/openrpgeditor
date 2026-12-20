#pragma once
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"

namespace editor {
class HeaderedGroupBox final : public glacier::GroupBox {
public:
  explicit HeaderedGroupBox(std::string title = {}, glacier::Widget* parent = nullptr);
  void setTitle(std::string title);
  void setInlineHeaderWidth(float width) {
    m_inlineWidth = width;
    setGeometry(geometry());
  }
  void setCheckable(bool enabled);
  [[nodiscard]] bool isCheckable() const noexcept { return m_toggle->isVisible(); }
  [[nodiscard]] bool isChecked() const noexcept { return isCheckable() && m_toggle->isChecked(); }
  void setChecked(bool checked);
  glacier::Signal<bool> toggled;
  glacier::Signal<bool> clicked;
  bool handleEvent(const glacier::render::InputEvent& event);
  void setGeometry(const glacier::Rect& rect) override;
  [[nodiscard]] glacier::Rect contentsRect() const noexcept override;
  [[nodiscard]] glacier::Size sizeHint() const override;

protected:
  bool allowsChildInput(const glacier::Widget& child) const noexcept override;
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  [[nodiscard]] bool hasHeader() const { return isCheckable() || !title().empty(); }
  float m_inlineWidth{};
  glacier::CheckBox* m_toggle;
};
} // namespace editor
