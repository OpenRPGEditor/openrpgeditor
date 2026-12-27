#pragma once

#include "glacier/Glacier.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace editor {
class MapShiftDialog final : public glacier::Dialog {
public:
  MapShiftDialog();
  void open(int width, int height);
  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event, glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  [[nodiscard]] int dx() const {
    return m_x ? m_x->value() : 0;
  }

  [[nodiscard]] int dy() const {
    return m_y ? m_y->value() : 0;
  }

private:
  void placeControls();

  glacier::Widget* m_buttonRow{};
  glacier::JsonLayout* m_form{};
  glacier::SpinBox* m_x{};
  glacier::SpinBox* m_y{};
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::DialogButtonBox m_box;
  bool m_rtl{};
  bool m_ready{};
};
} // namespace editor
