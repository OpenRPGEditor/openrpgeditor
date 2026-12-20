#pragma once
#include "glacier/widgets/containers/GroupBox.hpp"

namespace editor {
class HeaderedGroupBox final : public glacier::GroupBox {
public:
  using GroupBox::GroupBox;
  [[nodiscard]] glacier::Rect contentsRect() const noexcept override;
  [[nodiscard]] glacier::Size sizeHint() const override;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
};
} // namespace editor
