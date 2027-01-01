#pragma once
#include "Database/Globals.hpp"
#include "Editor/Map/Commands/CharacterTargetsPriv.hpp"
#include "Editor/Map/Commands/CommandReference.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"
#include <array>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace editor {
class EventPageExtras;

class ConditionalForm final : public glacier::Widget {
public:
  explicit ConditionalForm(glacier::Widget* parent = nullptr);

  bool ready() const {
    return m_ready;
  }

  bool load(const nlohmann::ordered_json& args, EventPageExtras* source, bool mz);

  const nlohmann::ordered_json& parameters() const {
    return m_drafts.at(static_cast<std::size_t>(m_type));
  }

  void setMap(const MapState* map, const nlohmann::ordered_json& draft) {
    m_characters.setMap(map, draft);
  }

  void setTroopMembers(const std::vector<std::string>& names) {
    m_members = names;
  }

  void translate();

  void focusCurrent() {
    m_types.at(static_cast<std::size_t>(m_type))->setFocused(true);
  }

  bool handle(const glacier::render::InputEvent& event);
  void renderPopups(glacier::render::Renderer&, const glacier::Theme&);
  void hidePopups();
  glacier::Signal<> changed;

private:
  void updateEnemy(bool hide);
  void updateCharacter(bool hide);
  void update();
  void store();
  void showPage(int page);
  EventPageExtras* m_source{};
  ObjectPicker m_picker;
  bool m_ready{}, m_loading{}, m_mz{};
  glacier::TabWidget* m_tabs{};
  std::array<glacier::Widget*, 4> m_pages{};
  std::array<glacier::RadioButton*, magic_enum::enum_integer(ConditionType::Vehicle) + 1> m_types{};
  std::array<nlohmann::ordered_json, magic_enum::enum_integer(ConditionType::Vehicle) + 1> m_drafts;
  ConditionType m_type{ConditionType::Switch};
  ActorConditionType m_actorTest{ActorConditionType::In_The_Party};
  std::size_t m_pickerField{};
  std::array<glacier::PushButton*, 3> m_names{};
  std::array<glacier::SpinBox*, 3> m_ids{};
  glacier::RadioButton *m_constant{}, *m_variable{}, *m_appeared{}, *m_state{};
  glacier::SpinBox *m_threshold{}, *m_minutes{}, *m_seconds{}, *m_character{}, *m_gold{};
  CharacterTargets m_characters;
  std::vector<int> m_characterIds;
  glacier::ComboBox* m_characterChoice{};
  glacier::ComboBox* m_enemy{};
  std::vector<std::string> m_members;
  std::vector<int> m_slots;
  glacier::ComboBox *m_switch{}, *m_comparison{}, *m_letter{}, *m_self{}, *m_timer{}, *m_direction{}, *m_vehicle{}, *m_goldComparison{}, *m_key{}, *m_keyState{};
  std::array<glacier::RadioButton*, magic_enum::enum_integer(ActorConditionType::State) + 1> m_actorTests{};
  std::array<CommandReference, 5> m_actorObjects{};
  CommandReference m_actor, m_enemyState, m_item, m_weapon, m_armor;
  CommandReference* m_picking{};

  glacier::LineEdit* m_name{};
  glacier::CheckBox *m_weaponEquipped{}, *m_armorEquipped{};
  glacier::ScriptEditor* m_script{};
  std::vector<glacier::ComboBox*> m_choices;
};
} // namespace editor
