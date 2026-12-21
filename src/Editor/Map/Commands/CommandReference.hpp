#pragma once
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/SpinBox.hpp"

namespace editor {
class FormBindings;
class ObjectPicker;

// Bind an editor ID to its named button. The numeric field remains available
// to offline tools when there is no loaded catalogue.
class CommandReference {
public:
  enum class Kind {
    Actor,
    Class,
    Skill,
    Item,
    Weapon,
    Armor,
    State
  };

  void bind(FormBindings& form, std::string_view id, Kind kind);
  void load(int id);
  void setEnabled(bool enabled, bool hideDisabled = true);

  int value() const {
    return m_id->value();
  }

  void open(ObjectPicker& picker, bool grouped) const;
  void accept(int id);
  glacier::Signal<> requested;
  glacier::Signal<> changed;

private:
  void refresh();
  Kind m_kind{};
  glacier::SpinBox* m_id{};
  glacier::PushButton* m_button{};
  std::string m_caption;
  bool m_hideDisabled = true;
};
} // namespace editor
