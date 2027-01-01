#include "Editor/Map/Commands/ConditionalForm.hpp"
#include "Database/CommandValidation.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/ConditionalForm.ui.hpp"
#include "Editor/Map/Commands/TroopMemberChoicesPriv.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;

enum class Page : std::uint8_t {
  Data,
  Actor,
  Entity,
  Misc,
};

constexpr std::array PAGES{
    Page::Data, Page::Data, Page::Data, Page::Data, Page::Actor, Page::Entity, Page::Entity, Page::Misc, Page::Misc, Page::Misc, Page::Misc, Page::Misc, Page::Misc, Page::Entity,
};
constexpr std::array DIRECTIONS{Direction::Down, Direction::Left, Direction::Right, Direction::Up};
constexpr auto FIRST_OBJECT = magic_enum::enum_integer(ActorConditionType::Class);
constexpr int SECONDS_PER_MINUTE = 60;
constexpr int MAX_MINUTES = 99;
constexpr int MAX_SECONDS = ((MAX_MINUTES + 1) * SECONDS_PER_MINUTE) - 1;
constexpr int MAX_AMOUNT = 99999999;

constexpr std::array KEYS{"ok", "cancel", "shift", "down", "left", "right", "up", "pageup", "pagedown"};

// Preserve extended and unsupported conditions in the general command editor.
bool supports(ConditionType type, const Json& args) {
  const auto number = [&](std::size_t slot, int low, int high) {
    if (slot >= args.size()) {
      return false;
    }

    const auto value = rpgm::wholeNumber(args.at(slot));
    return value && *value >= low && *value <= high;
  };

  const auto option = [&](std::size_t slot, auto first, auto last) {
    return number(slot, magic_enum::enum_integer(first), magic_enum::enum_integer(last));
  };

  auto id = [&](size_t i) {
    return number(i, 1, ObjectLimits::UNLIMITED);
  };

  switch (type) {
  case ConditionType::Switch:
    return id(1) && option(2, ValueControl::ON, ValueControl::OFF);
  case ConditionType::Variable:
    return id(1) && option(2, VariableComparisonSource::Constant, VariableComparisonSource::Variable) &&
           (args.at(2) == magic_enum::enum_integer(VariableComparisonSource::Constant) ? number(3, -MAX_AMOUNT, MAX_AMOUNT) : id(3)) &&
           option(4, VariableComparisonType::_set__del_Equal_To, VariableComparisonType::_not__set__del_Not_Equal_to);
  case ConditionType::Self_Switch:
    return option(2, ValueControl::ON, ValueControl::OFF) && (args.at(1) == "A" || args.at(1) == "B" || args.at(1) == "C" || args.at(1) == "D");
  case ConditionType::Timer:
    return number(1, 0, MAX_SECONDS) && option(2, TimerComparisonType::_gteq__del_Greater_than_or_Equal_to, TimerComparisonType::_lteq__del_Less_than_or_Equal_to);
  case ConditionType::Actor:
    return id(1) && option(2, ActorConditionType::In_The_Party, ActorConditionType::State) &&
           (args.at(2) == magic_enum::enum_integer(ActorConditionType::In_The_Party) ||
            (args.at(2) == magic_enum::enum_integer(ActorConditionType::Name) ? args.size() > 3 && args.at(3).is_string() : id(3)));
  case ConditionType::Enemy:
    return number(1, 0, ObjectLimits::UNLIMITED) && option(2, EnemyConditionType::Appeared, EnemyConditionType::State) &&
           (args.at(2) == magic_enum::enum_integer(EnemyConditionType::Appeared) || id(3));
  case ConditionType::Character:
    return number(1, -1, ObjectLimits::UNLIMITED) && option(2, Direction::Down, Direction::Up) && magic_enum::enum_contains<Direction>(args.at(2).get<int>());
  case ConditionType::Gold:
    return number(1, 0, MAX_AMOUNT) && option(2, GoldComparisonType::_gteq__del_Greater_than_or_Equal_to, GoldComparisonType::_lt__del_Less_than);
  case ConditionType::Item:
    return id(1);
  case ConditionType::Weapon:
  case ConditionType::Armor:
    return id(1) && args.size() > 2 && args.at(2).is_boolean();
  case ConditionType::Button:
    return args.size() > 1 && args.at(1).is_string() && std::ranges::find(KEYS, args.at(1).get_ref<const std::string&>()) != KEYS.end() &&
           (args.size() == 2 || option(2, ConditionalBranchCommand::ButtonState::Pressed, ConditionalBranchCommand::ButtonState::Repeated));
  case ConditionType::Script:
    return args.size() > 1 && args.at(1).is_string();
  case ConditionType::Vehicle:
    return option(1, VehicleType::Boat, VehicleType::Airship);
  }

  return false;
}
} // namespace

ConditionalForm::ConditionalForm(glacier::Widget* parent)
: glacier::Widget(parent) {
  auto* layout = setLayout<glacier::VBoxLayout>();
  layout->setMargins({});
  auto* content = emplaceChild<glacier::JsonLayout>();
  layout->addWidget(content);
  content->factory().registerType<EllipsisButton>("EllipsisButton", "Buttons", "PushButton");
  FormBindings form(*content, "ConditionalForm");
  if (!form.load<glacier::generated::CONDITIONAL_FORM>()) {
    return;
  }

  form.bind(m_tabs, "branchTabs");
  for (size_t i = 0; i < m_pages.size(); ++i) {
    form.bind(m_pages.at(i), std::format("page{}", i));
  }

  for (size_t i = 0; i < m_types.size(); ++i) {
    form.bind(m_types.at(i), std::format("condition{}", i));
  }

  for (size_t i = 0; i < m_actorTests.size(); ++i) {
    form.bind(m_actorTests.at(i), std::format("actorTest{}", i));
  }

  using Kind = CommandReference::Kind;
  constexpr std::array targets{Kind::Class, Kind::Skill, Kind::Weapon, Kind::Armor, Kind::State};
  for (size_t i = 0; i < m_actorObjects.size(); ++i) {
    m_actorObjects.at(i).bind(form, std::format("actorObject{}", i + FIRST_OBJECT), targets.at(i));
  }

  form.bind(m_names[0], "switchName");
  form.bind(m_names[1], "variableName");
  form.bind(m_names[2], "compareName");
  form.bind(m_ids.at(0), "switchId");
  form.bind(m_ids.at(1), "leftId");
  form.bind(m_ids.at(2), "rightId");
  form.bind(m_constant, "constantTest");
  form.bind(m_variable, "variableTest");
  form.bind(m_appeared, "appeared");
  form.bind(m_state, "enemyState");
  form.bind(m_threshold, "threshold");
  form.bind(m_minutes, "minutes");
  form.bind(m_seconds, "seconds");
  m_actor.bind(form, "actorId", Kind::Actor);
  form.bind(m_enemy, "enemyIndex");
  m_enemyState.bind(form, "stateId", Kind::State);
  form.bind(m_character, "characterId");
  form.bind(m_characterChoice, "characterChoice");
  form.bind(m_gold, "gold");
  m_item.bind(form, "itemId", Kind::Item);
  m_weapon.bind(form, "weaponId", Kind::Weapon);
  m_armor.bind(form, "armorId", Kind::Armor);
  form.bind(m_switch, "switchState");
  form.bind(m_comparison, "comparison");
  form.bind(m_letter, "letter");
  form.bind(m_self, "selfState");
  form.bind(m_timer, "timerComparison");
  form.bind(m_direction, "direction");
  form.bind(m_vehicle, "vehicle");
  form.bind(m_goldComparison, "goldComparison");
  form.bind(m_key, "key");
  form.bind(m_keyState, "keyState");
  form.bind(m_name, "actorName");
  form.bind(m_weaponEquipped, "weaponEquipped");
  form.bind(m_armorEquipped, "armorEquipped");
  form.bind(m_script, "conditionScript");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_loading = true;

  m_script->setSizePolicy(glacier::SizePolicy::ignored());
  for (auto* page : m_pages) {
    m_tabs->addTab("");
  }

  m_tabs->setScrollButtonsVisible(false);
  m_tabs->currentChanged.connect([this](int page) {
    showPage(page);
  });

  m_choices = {m_characterChoice, m_enemy, m_switch, m_self, m_comparison, m_letter, m_timer, m_direction, m_vehicle, m_goldComparison, m_key, m_keyState};
  translate();
  for (size_t i = 0; i < m_types.size(); ++i) {
    m_types.at(i)->clicked.connect([this, i] {
      m_type = static_cast<ConditionType>(i);
      store();
    });
  }

  for (size_t i = 0; i < m_actorTests.size(); ++i) {
    m_actorTests.at(i)->clicked.connect([this, i] {
      m_actorTest = static_cast<ActorConditionType>(i);
      store();
    });
  }

  auto pair = [this](glacier::RadioButton* first, glacier::RadioButton* second) {
    first->clicked.connect([this, second] {
      second->setChecked(false);
      store();
    });

    second->clicked.connect([this, first] {
      first->setChecked(false);
      store();
    });
  };

  pair(m_constant, m_variable);
  pair(m_appeared, m_state);
  for (size_t i = 0; i < m_names.size(); ++i) {
    m_names.at(i)->clicked.connect([this, i] {
      if (m_source == nullptr) {
        return;
      }

      m_pickerField = i;
      m_source->openControlPicker(m_picker, m_ids.at(i)->value(), i != 0);
    });
  }

  m_picker.accepted.connect([this] {
    if (m_picking) {
      m_picking->accept(m_picker.selectedId());
    } else {
      m_ids.at(m_pickerField)->setValue(m_picker.selectedId());
    }
  });

  m_picker.finished.connect([this](glacier::DialogCode) {
    m_picking = nullptr;
    update();
  });

  auto notify = [this](auto) {
    store();
  };

  for (auto* choice : m_choices) {
    choice->currentIndexChanged.connect(notify);
  }

  auto range = [&](glacier::SpinBox* spin, int low, int high) {
    spin->setRange(low, high);
    spin->valueChanged.connect(notify);
  };

  for (auto* spin : m_ids) {
    range(spin, 1, ObjectLimits::UNLIMITED);
  }

  auto connectRecord = [this](CommandReference& record) {
    record.requested.connect([this, &record] {
      m_picking = &record;
      record.open(m_picker, m_source && m_source->groupedObjects());
    });

    record.changed.connect([this] {
      store();
    });
  };

  for (auto& record : m_actorObjects) {
    connectRecord(record);
  }

  for (auto* record : {&m_actor, &m_enemyState, &m_item, &m_weapon, &m_armor}) {
    connectRecord(*record);
  }

  range(m_character, -1, ObjectLimits::UNLIMITED);
  range(m_gold, 0, MAX_AMOUNT);
  range(m_threshold, -MAX_AMOUNT, MAX_AMOUNT);
  range(m_minutes, 0, MAX_MINUTES);
  range(m_seconds, 0, SECONDS_PER_MINUTE - 1);
  m_name->textChanged.connect(notify);
  m_script->textChanged.connect(notify);
  m_weaponEquipped->toggled.connect(notify);
  m_armorEquipped->toggled.connect(notify);
  m_loading = false;
}

void ConditionalForm::translate() {
  const bool loading = m_loading;
  m_loading = true;
  m_tabs->setTabText(magic_enum::enum_integer(Page::Data), glacier::tr("Data"));
  m_tabs->setTabText(magic_enum::enum_integer(Page::Actor), glacier::tr("Actor"));
  m_tabs->setTabText(magic_enum::enum_integer(Page::Entity), glacier::tr("Entity"));
  m_tabs->setTabText(magic_enum::enum_integer(Page::Misc), glacier::tr("Misc"));
  auto set = [](glacier::ComboBox* choice, std::vector<std::string> items) {
    int index = choice->currentIndex();
    choice->setItems(std::move(items));
    choice->setCurrentIndex(index < 0 ? 0 : index);
  };

  for (auto* choice : {m_switch, m_self}) {
    set(choice, {glacier::tr("ON"), glacier::tr("OFF")});
  }

  set(m_comparison, {"=", "≥", "≤", ">", "<", "≠"});
  set(m_letter, {"A", "B", "C", "D"});
  set(m_timer, {glacier::tr("At least"), glacier::tr("At most")});
  set(m_direction, {glacier::tr("Down"), glacier::tr("Left"), glacier::tr("Right"), glacier::tr("Up")});
  set(m_vehicle, {glacier::tr("Boat"), glacier::tr("Ship"), glacier::tr("Airship")});
  set(m_goldComparison, {glacier::tr("At least"), glacier::tr("At most"), glacier::tr("Less than")});
  set(m_key, {glacier::tr("OK"), glacier::tr("Cancel"), glacier::tr("Shift"), glacier::tr("Down"), glacier::tr("Left"), glacier::tr("Right"), glacier::tr("Up"), glacier::tr("Page Up"),
              glacier::tr("Page Down")});
  set(m_keyState, {glacier::tr("Pressed"), glacier::tr("Triggered"), glacier::tr("Repeated")});
  m_character->setToolTip(glacier::tr("−1 for the player, 0 for this event, or an event ID"));
  m_loading = loading;
}

bool ConditionalForm::load(const Json& args, EventPageExtras* source, bool mz) {
  if (!validCommandParameters(magic_enum::enum_integer(EventCode::Conditional_Branch), args)) {
    return false;
  }

  const auto type = magic_enum::enum_cast<ConditionType>(args.front().get<int>());
  if (!type || !supports(*type, args)) {
    return false;
  }

  m_source = source;
  m_mz = mz;
  m_loading = true;
  m_drafts = ConditionalBranchCommand::defaultParameters();
  m_type = *type;
  m_drafts.at(static_cast<std::size_t>(m_type)) = args;
  const auto draft = [&](ConditionType type) -> const Json& {
    return m_drafts.at(static_cast<std::size_t>(type));
  };

  const auto parameter = [&](ConditionType type, std::size_t slot) {
    return draft(type).at(slot).get<int>();
  };

  m_switch->setCurrentIndex(parameter(ConditionType::Switch, 2));
  m_ids.at(0)->setValue(parameter(ConditionType::Switch, 1));
  m_ids.at(1)->setValue(parameter(ConditionType::Variable, 1));
  m_ids.at(2)->setValue(parameter(ConditionType::Variable, 2) == magic_enum::enum_integer(VariableComparisonSource::Variable) ? parameter(ConditionType::Variable, 3) : 1);
  m_threshold->setValue(parameter(ConditionType::Variable, 2) == magic_enum::enum_integer(VariableComparisonSource::Constant) ? parameter(ConditionType::Variable, 3) : 0);
  m_constant->setChecked(parameter(ConditionType::Variable, 2) == magic_enum::enum_integer(VariableComparisonSource::Constant));
  m_variable->setChecked(parameter(ConditionType::Variable, 2) == magic_enum::enum_integer(VariableComparisonSource::Variable));
  m_comparison->setCurrentIndex(parameter(ConditionType::Variable, 4));
  m_letter->setCurrentIndex(draft(ConditionType::Self_Switch).at(1).get_ref<const std::string&>().front() - 'A');
  m_self->setCurrentIndex(parameter(ConditionType::Self_Switch, 2));
  m_timer->setCurrentIndex(parameter(ConditionType::Timer, 2));
  m_minutes->setValue(parameter(ConditionType::Timer, 1) / SECONDS_PER_MINUTE);
  m_seconds->setValue(parameter(ConditionType::Timer, 1) % SECONDS_PER_MINUTE);
  m_actor.load(parameter(ConditionType::Actor, 1));
  m_actorTest = static_cast<ActorConditionType>(parameter(ConditionType::Actor, 2));
  m_name->setText(m_actorTest == ActorConditionType::Name ? draft(ConditionType::Actor).at(3).get<std::string>() : std::string{});
  for (size_t i = 0; i < m_actorObjects.size(); ++i) {
    m_actorObjects.at(i).load(magic_enum::enum_integer(m_actorTest) == static_cast<int>(i) + FIRST_OBJECT ? parameter(ConditionType::Actor, 3) : 1);
  }

  m_enemy->setItems({});
  m_appeared->setChecked(parameter(ConditionType::Enemy, 2) == magic_enum::enum_integer(EnemyConditionType::Appeared));
  m_state->setChecked(parameter(ConditionType::Enemy, 2) == magic_enum::enum_integer(EnemyConditionType::State));
  m_enemyState.load(parameter(ConditionType::Enemy, 2) == magic_enum::enum_integer(EnemyConditionType::State) ? parameter(ConditionType::Enemy, 3) : 1);
  m_characterChoice->setItems({});
  m_character->setValue(parameter(ConditionType::Character, 1));
  m_direction->setCurrentIndex(static_cast<int>(std::ranges::find(DIRECTIONS, static_cast<Direction>(parameter(ConditionType::Character, 2))) - DIRECTIONS.begin()));
  m_gold->setValue(parameter(ConditionType::Gold, 1));
  m_goldComparison->setCurrentIndex(parameter(ConditionType::Gold, 2));
  m_item.load(parameter(ConditionType::Item, 1));
  m_weapon.load(parameter(ConditionType::Weapon, 1));
  m_armor.load(parameter(ConditionType::Armor, 1));
  m_weaponEquipped->setChecked(draft(ConditionType::Weapon).at(2) == true);
  m_armorEquipped->setChecked(draft(ConditionType::Armor).at(2) == true);
  const auto& key = draft(ConditionType::Button).at(1).get_ref<const std::string&>();
  m_key->setCurrentIndex(int(std::ranges::find(KEYS, key) - KEYS.begin()));
  m_keyState->setCurrentIndex(draft(ConditionType::Button).size() > 2 ? parameter(ConditionType::Button, 2) : magic_enum::enum_integer(ConditionalBranchCommand::ButtonState::Pressed));
  m_keyState->setVisible(m_mz || draft(ConditionType::Button).size() > 2);
  ore::script::configureGameScript(*m_script, mz);
  m_script->setText(draft(ConditionType::Script).at(1).get<std::string>());
  m_vehicle->setCurrentIndex(parameter(ConditionType::Vehicle, 1));
  const int page = magic_enum::enum_integer(PAGES.at(static_cast<std::size_t>(m_type)));
  m_tabs->setCurrentIndex(page);
  showPage(page);
  update();
  m_loading = false;
  return true;
}

void ConditionalForm::showPage(int page) {
  for (size_t i = 0; i < m_pages.size(); ++i) {
    m_pages.at(i)->setVisible(std::cmp_equal(i, page));
  }
}

void ConditionalForm::updateEnemy(bool hide) {
  const bool enabled = m_type == ConditionType::Enemy;
  m_enemy->setEnabled(enabled);
  if (!enabled && hide) {
    if (!m_enemy->items().empty()) {
      m_enemy->setItems({});
    }

    return;
  }

  if (!m_enemy->items().empty()) {
    return;
  }

  auto labels = troopMemberChoices(m_members);
  m_slots.clear();
  for (std::size_t slot = 0; slot < labels.size(); ++slot) {
    m_slots.push_back(static_cast<int>(slot));
  }

  // A saved command can still refer to a slot removed from the formation.
  const auto member = m_drafts.at(magic_enum::enum_integer(ConditionType::Enemy)).at(1).get<int>();
  if (std::cmp_greater_equal(member, labels.size())) {
    labels.push_back(std::format("#{}", static_cast<long long>(member) + 1));
    m_slots.push_back(member);
  }

  const bool loading = std::exchange(m_loading, true);
  m_enemy->setItems(std::move(labels));
  m_enemy->setCurrentIndex(static_cast<int>(std::ranges::find(m_slots, member) - m_slots.begin()));
  m_loading = loading;
}

void ConditionalForm::updateCharacter(bool hide) {
  const bool enabled = m_type == ConditionType::Character;
  const bool mapped = m_characters.hasMap();
  m_character->setVisible(!mapped);
  m_character->setEnabled(enabled && !mapped);
  m_characterChoice->setVisible(mapped);
  m_characterChoice->setEnabled(enabled && mapped);
  if (!mapped || (!enabled && hide)) {
    if (!m_characterChoice->items().empty()) {
      m_characterChoice->setItems({});
    }

    return;
  }

  if (!m_characterChoice->items().empty()) {
    return;
  }

  const auto target = m_drafts.at(magic_enum::enum_integer(ConditionType::Character)).at(1).get<int>();
  m_characterIds.clear();
  std::vector<std::string> labels;
  for (auto& [id, label] : m_characters.choices(true, target)) {
    m_characterIds.push_back(id);
    labels.push_back(std::move(label));
  }

  const bool loading = std::exchange(m_loading, true);
  m_characterChoice->setItems(std::move(labels));
  m_characterChoice->setCurrentIndex(static_cast<int>(std::ranges::find(m_characterIds, target) - m_characterIds.begin()));
  m_loading = loading;
}

void ConditionalForm::update() {
  for (size_t i = 0; i < m_types.size(); ++i) {
    m_types.at(i)->setChecked(static_cast<std::size_t>(m_type) == i);
  }

  for (size_t i = 0; i < m_actorTests.size(); ++i) {
    m_actorTests.at(i)->setChecked(static_cast<std::size_t>(m_actorTest) == i);
    m_actorTests.at(i)->setEnabled(m_type == ConditionType::Actor);
  }

  for (size_t i = 0; i < m_ids.size(); ++i) {
    auto* id = m_ids.at(i);
    auto* name = m_names.at(i);
    id->setVisible(m_source == nullptr);
    name->setVisible(m_source != nullptr);
    if (m_source != nullptr) {
      name->setText(m_source->controlLabel(id->value(), i != 0));
    }

    const bool enabled = i == 0 ? m_type == ConditionType::Switch : m_type == ConditionType::Variable && (i == 1 || m_variable->isChecked());
    id->setEnabled(enabled);
    name->setEnabled(enabled);
  }

  m_switch->setEnabled(m_type == ConditionType::Switch);
  m_constant->setEnabled(m_type == ConditionType::Variable);
  m_variable->setEnabled(m_type == ConditionType::Variable);
  m_comparison->setEnabled(m_type == ConditionType::Variable);
  m_threshold->setEnabled(m_type == ConditionType::Variable && m_constant->isChecked());
  m_letter->setEnabled(m_type == ConditionType::Self_Switch);
  m_self->setEnabled(m_type == ConditionType::Self_Switch);
  m_timer->setEnabled(m_type == ConditionType::Timer);
  m_minutes->setEnabled(m_type == ConditionType::Timer);
  m_seconds->setEnabled(m_type == ConditionType::Timer);
  const bool hide = m_source == nullptr || m_source->hideDisabledValues();
  m_actor.setEnabled(m_type == ConditionType::Actor, hide);
  for (size_t i = 0; i < m_actorObjects.size(); ++i) {
    m_actorObjects.at(i).setEnabled(m_type == ConditionType::Actor && magic_enum::enum_integer(m_actorTest) == static_cast<int>(i) + FIRST_OBJECT, hide);
  }

  m_name->setEnabled(m_type == ConditionType::Actor && m_actorTest == ActorConditionType::Name);
  updateEnemy(hide);
  m_appeared->setEnabled(m_type == ConditionType::Enemy);
  m_state->setEnabled(m_type == ConditionType::Enemy);
  m_enemyState.setEnabled(m_type == ConditionType::Enemy && m_state->isChecked(), hide);
  updateCharacter(hide);
  m_direction->setEnabled(m_type == ConditionType::Character);
  m_vehicle->setEnabled(m_type == ConditionType::Vehicle);
  m_gold->setEnabled(m_type == ConditionType::Gold);
  m_goldComparison->setEnabled(m_type == ConditionType::Gold);
  m_item.setEnabled(m_type == ConditionType::Item, hide);
  m_weapon.setEnabled(m_type == ConditionType::Weapon, hide);
  m_weaponEquipped->setEnabled(m_type == ConditionType::Weapon);
  m_armor.setEnabled(m_type == ConditionType::Armor, hide);
  m_armorEquipped->setEnabled(m_type == ConditionType::Armor);
  m_key->setEnabled(m_type == ConditionType::Button);
  m_keyState->setEnabled(m_type == ConditionType::Button);
  m_script->setEnabled(m_type == ConditionType::Script);
}

void ConditionalForm::store() {
  if (m_loading) {
    return;
  }

  auto& args = m_drafts.at(static_cast<std::size_t>(m_type));
  const auto setNumber = [&](std::size_t slot, int value) {
    auto& field = args.at(slot);
    if (field != value) {
      field = value;
    }
  };

  switch (m_type) {
  case ConditionType::Switch:
    setNumber(1, m_ids.at(0)->value());
    setNumber(2, m_switch->currentIndex());
    break;
  case ConditionType::Variable:
    setNumber(1, m_ids.at(1)->value());
    setNumber(2, m_variable->isChecked() ? magic_enum::enum_integer(VariableComparisonSource::Variable) : magic_enum::enum_integer(VariableComparisonSource::Constant));
    setNumber(3, m_variable->isChecked() ? m_ids.at(2)->value() : m_threshold->value());
    setNumber(4, m_comparison->currentIndex());
    break;
  case ConditionType::Self_Switch:
    args.at(1) = std::string(1, static_cast<char>('A' + m_letter->currentIndex()));
    setNumber(2, m_self->currentIndex());
    break;
  case ConditionType::Timer:
    setNumber(1, (SECONDS_PER_MINUTE * m_minutes->value()) + m_seconds->value());
    setNumber(2, m_timer->currentIndex());
    break;
  case ConditionType::Actor:
    setNumber(1, m_actor.value());
    setNumber(2, magic_enum::enum_integer(m_actorTest));
    if (m_actorTest >= ActorConditionType::Name && args.size() < 4) {
      args.push_back(nullptr);
    }

    if (m_actorTest == ActorConditionType::Name) {
      args.at(3) = std::string(m_name->text());
    } else if (m_actorTest >= ActorConditionType::Class) {
      setNumber(3, m_actorObjects.at(static_cast<std::size_t>(magic_enum::enum_integer(m_actorTest) - FIRST_OBJECT)).value());
    } else if (args.size() == 4) {
      args.erase(3);
    }

    break;
  case ConditionType::Enemy:
    if (m_enemy->currentIndex() >= 0) {
      setNumber(1, m_slots.at(static_cast<std::size_t>(m_enemy->currentIndex())));
    }

    setNumber(2, m_state->isChecked() ? magic_enum::enum_integer(EnemyConditionType::State) : magic_enum::enum_integer(EnemyConditionType::Appeared));
    if (m_state->isChecked()) {
      if (args.size() < 4) {
        args.push_back(m_enemyState.value());
      } else {
        setNumber(3, m_enemyState.value());
      }
    } else if (args.size() == 4) {
      args.erase(3);
    }

    break;
  case ConditionType::Character:
    if (!m_characters.hasMap()) {
      setNumber(1, m_character->value());
    } else if (m_characterChoice->currentIndex() >= 0) {
      setNumber(1, m_characterIds.at(static_cast<std::size_t>(m_characterChoice->currentIndex())));
    }

    setNumber(2, magic_enum::enum_integer(DIRECTIONS.at(static_cast<std::size_t>(m_direction->currentIndex()))));
    break;
  case ConditionType::Gold:
    setNumber(1, m_gold->value());
    setNumber(2, m_goldComparison->currentIndex());
    break;
  case ConditionType::Item:
    setNumber(1, m_item.value());
    break;
  case ConditionType::Weapon:
    setNumber(1, m_weapon.value());
    args.at(2) = m_weaponEquipped->isChecked();
    break;
  case ConditionType::Armor:
    setNumber(1, m_armor.value());
    args.at(2) = m_armorEquipped->isChecked();
    break;
  case ConditionType::Button:
    if (m_key->currentIndex() >= 0) {
      args.at(1) = KEYS.at(static_cast<std::size_t>(m_key->currentIndex()));
    }

    if (m_keyState->isVisible()) {
      if (args.size() < 3) {
        args.push_back(m_keyState->currentIndex());
      } else {
        setNumber(2, m_keyState->currentIndex());
      }
    }

    break;
  case ConditionType::Script:
    args.at(1) = std::string(m_script->text());
    break;
  case ConditionType::Vehicle:
    setNumber(1, m_vehicle->currentIndex());
    break;
  }

  update();
  changed.emit();
}

void ConditionalForm::hidePopups() {
  for (auto* choice : m_choices) {
    choice->hidePopup();
  }

  if (m_picker.isOpen()) {
    m_picker.reject();
  }
}

void ConditionalForm::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  for (auto* choice : m_choices) {
    choice->pollPopupEvents();
    choice->renderPopup(renderer, theme);
  }

  m_picker.render(renderer, theme);
}

bool ConditionalForm::handle(const glacier::render::InputEvent& event) {
  if (m_picker.handle(event)) {
    return true;
  }

  for (auto* choice : m_choices) {
    if (choice->handlePopupEvent(event)) {
      return true;
    }
  }

  using enum glacier::render::InputEventType;
  if (event.type == KeyTab && event.control) {
    m_tabs->setCurrentIndex((m_tabs->currentIndex() + m_tabs->count() + (event.shift ? -1 : 1)) % m_tabs->count());
    return true;
  }

  if (event.type == MouseDown && m_tabs->geometry().contains({event.x, event.y})) {
    m_tabs->handleEvent(event);
    return true;
  }

  return false;
}
} // namespace editor
