#pragma once
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <functional>
#include <map>
#include <vector>

namespace editor {
// IDs are independent of visible rows. Filtered and sparse databases keep
// their original numbering, including optional entries such as zero.
class ObjectPicker final : public glacier::Dialog {
public:
  using Objects = std::map<int, std::string>;
  // For contiguous, one-based catalogues only. The host owns undo and
  // persistence and may reject edits if the source changed while open.
  using Commit = std::function<bool(const Objects& before, const Objects& after)>;
  ObjectPicker();
  void open(std::string title, Objects objects, int current, bool grouped, Commit commit = {});
  [[nodiscard]] int selectedId() const;
  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  bool loadForm();
  void translate();
  void focus(glacier::Widget* widget);
  void select(int row);
  void editMaximum(bool editing);
  void resizeCatalogue();
  void modified();
  void commit(bool close);
  void filter();
  void showGroup(int group);
  void step(int direction);
  Commit m_commit;
  Objects m_original;
  Objects m_objects;
  std::vector<int> m_ranges;
  std::vector<int> m_ids;
  int m_selected{};
  int m_initial{};
  bool m_grouped{};
  bool m_rebuilding{};
  bool m_ready{};
  bool m_dirty{};
  bool m_editingMaximum{};
  bool m_replaceText{};
  glacier::JsonLayout* m_form{};
  glacier::Widget* m_buttonRow{};
  glacier::Widget* m_editing{};
  glacier::Label* m_nameLabel{};
  glacier::Label* m_message{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_maximum{};
  glacier::PushButton* m_changeMaximum{};
  glacier::PushButton* m_clear{};
  glacier::PushButton* m_pressed{};
  glacier::LineEdit* m_search{};
  glacier::TableView* m_groups{};
  glacier::TableView* m_results{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::Rect m_viewport{};
  glacier::Vec2 m_pointer{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
