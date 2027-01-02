#pragma once
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <optional>
#include <string>

enum class GameDataType;

namespace editor {
class FormBindings;
class EventPageExtras;
class ObjectPicker;

// Bind an editor ID to its named button. The numeric field remains available
// to offline tools when there is no loaded catalogue.
class CommandReference {
public:
  enum class Kind {
    Actor,
    PartyTarget,
    EquipmentSlot,
    EquipmentItem,
    Variable,
    Class,
    Skill,
    Item,
    Weapon,
    Armor,
    Troop,
    Tileset,
    State,
    CommonEvent,
    Enemy,
    Animation,
    Switch,
  };

  struct Source {
    Kind kind{};
    int actor{};
    int slot{};
  };

  [[nodiscard]] static std::optional<Kind> gameDataKind(GameDataType type);
  [[nodiscard]] static std::optional<std::string> controlCaption(const EventPageExtras* page, int id, bool variable);
  static void openControl(ObjectPicker& picker, EventPageExtras* page, int id, bool variable);

  [[nodiscard]] static std::optional<std::string> caption(Source source, int id);
  [[nodiscard]] static bool contains(Source source, int id);
  static void open(ObjectPicker& picker, Source source, int id, bool grouped);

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
