#pragma once
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <map>
#include <vector>

namespace editor {
// IDs are independent of visible rows. Filtered and sparse databases keep
// their original numbering, including optional entries such as zero.
class ObjectPicker final : public glacier::Dialog {
public:
  using Objects = std::map<int, std::string>;
  ObjectPicker();
  void open(std::string title, Objects objects, int current, bool grouped);
  [[nodiscard]] int selectedId() const;
  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  void filter();
  void showGroup(int group);
  void step(int direction);
  Objects m_objects;
  std::vector<int> m_ranges;
  std::vector<int> m_ids;
  int m_selected{};
  int m_initial{};
  bool m_grouped{};
  bool m_rebuilding{};
  glacier::LineEdit* m_search{};
  glacier::TableView* m_groups{};
  glacier::TableView* m_results{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Rect m_viewport{};
  glacier::Vec2 m_pointer{};
};
} // namespace editor
