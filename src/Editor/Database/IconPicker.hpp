#ifndef ORE_EDITOR_DATABASE_ICON_PICKER_HPP
#define ORE_EDITOR_DATABASE_ICON_PICKER_HPP
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"

#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/IconSheet.hpp"

namespace editor {
class IconPicker final : public glacier::Dialog {
public:
  IconPicker();
  void open(IconSheet sheet, int current);

  [[nodiscard]] int selected() const {
    return m_selected;
  }

  void layout(glacier::Rect area);
  void handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  class Grid;
  void translate();
  void placeControls();
  void select(int index);
  void reveal();
  [[nodiscard]] float cellSize() const;
  [[nodiscard]] glacier::Rect grid() const;
  [[nodiscard]] int hit(glacier::Vec2 point) const;
  void paintGrid(glacier::render::Renderer& renderer, const glacier::Theme& theme) const;

  glacier::JsonLayout* m_form{};
  glacier::ScrollArea* m_area{};
  glacier::Label* m_missing{};
  glacier::Label* m_index{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox m_box;
  glacier::DialogButtonBox::Buttons m_footer{};
  glacier::ScopedConnection m_translation;
  ViewPointer m_pointer;
  IconSheet m_sheet;
  glacier::Rect m_viewport{};
  int m_selected{-1};
  bool m_rtl{};
  bool m_ready{};
};
} // namespace editor

#endif
