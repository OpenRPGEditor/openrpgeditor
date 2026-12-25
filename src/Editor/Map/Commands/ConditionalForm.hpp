#pragma once
#include "Editor/Map/Commands/CommandReference.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"
#include <array>
#include <nlohmann/json.hpp>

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
    return m_drafts[m_type];
  }

  void translate();

  void focusCurrent() {
    m_types[m_type]->setFocused(true);
  }

  bool handle(const glacier::render::InputEvent& event);
  void renderPopups(glacier::render::Renderer&, const glacier::Theme&);
  void hidePopups();
  glacier::Signal<> changed;

private:
  void update();
  void store();
  void showPage(int page);
  EventPageExtras* m_source{};
  ObjectPicker m_picker;
  bool m_ready{}, m_loading{}, m_mz{};
  glacier::TabWidget* m_tabs{};
  std::array<glacier::Widget*, 4> m_pages{};
  std::array<glacier::RadioButton*, 14> m_types{};
  std::array<nlohmann::ordered_json, 14> m_drafts;
  int m_type{}, m_actorTest{}, m_pickerField{};
  std::array<glacier::PushButton*, 3> m_names{};
  std::array<glacier::SpinBox*, 3> m_ids{};
  glacier::RadioButton *m_constant{}, *m_variable{}, *m_appeared{}, *m_state{};
  glacier::SpinBox *m_threshold{}, *m_minutes{}, *m_seconds{}, *m_enemy{}, *m_character{}, *m_gold{};
  glacier::ComboBox *m_switch{}, *m_comparison{}, *m_letter{}, *m_self{}, *m_timer{}, *m_direction{}, *m_vehicle{}, *m_goldComparison{}, *m_key{}, *m_keyState{};
  std::array<glacier::RadioButton*, 7> m_actorTests{};
  std::array<CommandReference, 5> m_actorObjects{};
  CommandReference m_actor, m_enemyState, m_item, m_weapon, m_armor;
  CommandReference* m_picking{};

  glacier::LineEdit* m_name{};
  glacier::CheckBox *m_weaponEquipped{}, *m_armorEquipped{};
  glacier::ScriptEditor* m_script{};
  std::vector<glacier::ComboBox*> m_choices;
};
} // namespace editor
