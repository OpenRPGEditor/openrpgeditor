#pragma once
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace editor {
// IDs are independent of visible rows. Filtered and sparse databases keep
// their original numbering, including optional entries such as zero.
class ObjectPicker final : public glacier::Dialog {
public:
  static constexpr int NAME_LIMIT = 9999;
  using Objects = std::map<int, std::string>;
  // For contiguous, one-based catalogues only. The host owns undo and
  // persistence and may reject edits if the source changed while open.
  using Commit = std::function<bool(const Objects& before, const Objects& after)>;

  struct Position {
    int mapId{};
    int x{};
    int y{};
  };

  using CommitPosition = std::function<std::string(Position)>;
  ObjectPicker();
  void openPosition(std::string title, Objects maps, Position start, bool grouped, CommitPosition commit);
  void open(std::string title, Objects objects, int current, bool grouped, Commit commit = {}, int nameLimit = NAME_LIMIT);

  // Resize an indexed catalogue without exposing name changes. The host may
  // return a message to reject the size, or nullopt while checking references.
  using CheckMaximum = std::function<std::optional<std::string>(int)>;
  void openMaximum(std::string title, Objects objects, int current, bool grouped, int maximum, CheckMaximum check = {}, int minimum = 1, int ceiling = std::numeric_limits<int>::max() - 1);

  [[nodiscard]] int maximum() const {
    return m_limit.value_or(0);
  }

  [[nodiscard]] int selectedId() const;

  [[nodiscard]] std::optional<std::string> selectedName() const {
    const auto item = m_objects.find(m_selected);
    if (item == m_objects.end()) {
      return std::nullopt;
    }

    return item->second;
  }

  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer&, const glacier::Theme&) override;

private:
  bool loadForm();
  void translate();
  void focus(glacier::Widget* widget);
  void select(int row);
  void editMaximum(bool editing);
  void resizeCatalogue();
  void checkMaximum();
  void modified();
  void commit(bool close);
  void filter();
  void showCoordinates(bool enabled);
  [[nodiscard]] bool commitPosition();
  [[nodiscard]] glacier::LineEdit* focusedCoordinate() const;
  void showGroup(int group);
  void step(int direction);
  Commit m_commit;
  CommitPosition m_position;
  Position m_start;
  glacier::Widget* m_coordinates{};
  glacier::LineEdit* m_x{};
  glacier::LineEdit* m_y{};
  CheckMaximum m_check;
  // Zero is valid for an empty type list and still requires shrink confirmation.
  std::optional<int> m_limit;
  std::optional<int> m_confirm;
  std::optional<int> m_pending;
  int m_minimum{1};
  int m_ceiling{NAME_LIMIT};
  Objects m_original;
  Objects m_objects;
  std::vector<int> m_ranges;
  std::vector<int> m_ids;
  int m_selected{};
  int m_initial{};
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
  glacier::PushButton* m_groupObjects{};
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
