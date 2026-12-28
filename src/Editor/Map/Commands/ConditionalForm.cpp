#include "Editor/Map/Commands/ConditionalForm.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/ConditionalForm.ui.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
constexpr std::array PAGES{0, 0, 0, 0, 1, 2, 2, 3, 3, 3, 3, 3, 3, 2};
constexpr std::array KEYS{"ok", "cancel", "shift", "down", "left", "right", "up", "pageup", "pagedown"};

const std::array<Json, 14> DEFAULTS{Json{0, 1, 0}, Json{1, 1, 0, 0, 0}, Json{2, "A", 0},   Json{3, 60, 0},     Json{4, 1, 0},  Json{5, 0, 0}, Json{6, -1, 2},
                                    Json{7, 0, 0}, Json{8, 1},          Json{9, 1, false}, Json{10, 1, false}, Json{11, "ok"}, Json{12, ""},  Json{13, 0}};

// Preserve extended and unsupported conditions in the general command editor.
bool supports(const Json& args) {
  auto number = [&](size_t i, int lo, int hi) {
    return args.is_array() && args.size() > i && args[i].is_number_integer() && args[i] >= lo && args[i] <= hi;
  };

  if (!number(0, 0, 13)) {
    return false;
  }

  auto id = [&](size_t i) {
    return number(i, 1, ObjectLimits::UNLIMITED);
  };

  switch (args[0].get<int>()) {
  case 0:
    return id(1) && number(2, 0, 1);
  case 1:
    return id(1) && number(2, 0, 1) && (args[2] == 0 ? number(3, -99999999, 99999999) : id(3)) && number(4, 0, 5);
  case 2:
    return number(2, 0, 1) && (args[1] == "A" || args[1] == "B" || args[1] == "C" || args[1] == "D");
  case 3:
    return number(1, 0, 5999) && number(2, 0, 1);
  case 4:
    return id(1) && number(2, 0, 6) && (args[2] == 0 || (args[2] == 1 ? args.size() > 3 && args[3].is_string() : id(3)));
  case 5:
    return number(1, 0, 7) && number(2, 0, 1) && (args[2] == 0 || id(3));
  case 6:
    return number(1, -1, ObjectLimits::UNLIMITED) && number(2, 2, 8) && args.at(2).get<int>() % 2 == 0;
  case 7:
    return number(1, 0, 99999999) && number(2, 0, 2);
  case 8:
    return id(1);
  case 9:
  case 10:
    return id(1) && args.size() > 2 && args[2].is_boolean();
  case 11:
    return args.size() > 1 && args[1].is_string() && std::ranges::find(KEYS, args[1].get_ref<const std::string&>()) != KEYS.end() && (args.size() == 2 || number(2, 0, 2));
  case 12:
    return args.size() > 1 && args[1].is_string();
  case 13:
    return number(1, 0, 2);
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
    form.bind(m_pages[i], std::format("page{}", i));
  }

  for (size_t i = 0; i < m_types.size(); ++i) {
    form.bind(m_types[i], std::format("condition{}", i));
  }

  for (size_t i = 0; i < m_actorTests.size(); ++i) {
    form.bind(m_actorTests[i], std::format("actorTest{}", i));
  }

  using Kind = CommandReference::Kind;
  static constexpr std::array targets{Kind::Class, Kind::Skill, Kind::Weapon, Kind::Armor, Kind::State};
  for (size_t i = 0; i < m_actorObjects.size(); ++i) {
    m_actorObjects[i].bind(form, std::format("actorObject{}", i + 2), targets[i]);
  }

  form.bind(m_names[0], "switchName");
  form.bind(m_names[1], "variableName");
  form.bind(m_names[2], "compareName");
  form.bind(m_ids[0], "switchId");
  form.bind(m_ids[1], "leftId");
  form.bind(m_ids[2], "rightId");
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

  m_choices = {m_switch, m_self, m_comparison, m_letter, m_timer, m_direction, m_vehicle, m_goldComparison, m_key, m_keyState};
  translate();
  for (size_t i = 0; i < m_types.size(); ++i) {
    m_types[i]->clicked.connect([this, i] {
      m_type = int(i);
      store();
    });
  }

  for (size_t i = 0; i < m_actorTests.size(); ++i) {
    m_actorTests[i]->clicked.connect([this, i] {
      m_actorTest = int(i);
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
    m_names[i]->clicked.connect([this, i] {
      if (!m_source) {
        return;
      }

      m_pickerField = int(i);
      m_source->openControlPicker(m_picker, m_ids[i]->value(), i != 0);
    });
  }

  m_picker.accepted.connect([this] {
    if (m_picking) {
      m_picking->accept(m_picker.selectedId());
    } else {
      m_ids[m_pickerField]->setValue(m_picker.selectedId());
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
  range(m_enemy, 1, 8);
  range(m_gold, 0, 99999999);
  range(m_threshold, -99999999, 99999999);
  range(m_minutes, 0, 99);
  range(m_seconds, 0, 59);
  m_name->textChanged.connect(notify);
  m_script->textChanged.connect(notify);
  m_weaponEquipped->toggled.connect(notify);
  m_armorEquipped->toggled.connect(notify);
  m_loading = false;
}

void ConditionalForm::translate() {
  const bool loading = m_loading;
  m_loading = true;
  m_tabs->setTabText(0, glacier::tr("Data"));
  m_tabs->setTabText(1, glacier::tr("Actor"));
  m_tabs->setTabText(2, glacier::tr("Entity"));
  m_tabs->setTabText(3, glacier::tr("Misc"));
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
  if (!supports(args)) {
    return false;
  }

  m_source = source;
  m_mz = mz;
  m_loading = true;
  m_drafts = DEFAULTS;
  m_type = args[0].get<int>();
  m_drafts[m_type] = args;
  auto n = [&](int type, int slot) {
    return m_drafts[type][slot].get<int>();
  };

  m_switch->setCurrentIndex(n(0, 2));
  m_ids[0]->setValue(n(0, 1));
  m_ids[1]->setValue(n(1, 1));
  m_ids[2]->setValue(n(1, 2) == 1 ? n(1, 3) : 1);
  m_threshold->setValue(n(1, 2) == 0 ? n(1, 3) : 0);
  m_constant->setChecked(n(1, 2) == 0);
  m_variable->setChecked(n(1, 2) == 1);
  m_comparison->setCurrentIndex(n(1, 4));
  m_letter->setCurrentIndex(m_drafts[2][1].get_ref<const std::string&>()[0] - 'A');
  m_self->setCurrentIndex(n(2, 2));
  m_timer->setCurrentIndex(n(3, 2));
  m_minutes->setValue(n(3, 1) / 60);
  m_seconds->setValue(n(3, 1) % 60);
  m_actor.load(n(4, 1));
  m_actorTest = n(4, 2);
  m_name->setText(m_actorTest == 1 ? m_drafts[4][3].get<std::string>() : std::string{});
  for (size_t i = 0; i < m_actorObjects.size(); ++i) {
    m_actorObjects[i].load(m_actorTest == int(i) + 2 ? n(4, 3) : 1);
  }

  m_enemy->setValue(n(5, 1) + 1);
  m_appeared->setChecked(n(5, 2) == 0);
  m_state->setChecked(n(5, 2) == 1);
  m_enemyState.load(n(5, 2) == 1 ? n(5, 3) : 1);
  m_character->setValue(n(6, 1));
  m_direction->setCurrentIndex(n(6, 2) / 2 - 1);
  m_gold->setValue(n(7, 1));
  m_goldComparison->setCurrentIndex(n(7, 2));
  m_item.load(n(8, 1));
  m_weapon.load(n(9, 1));
  m_armor.load(n(10, 1));
  m_weaponEquipped->setChecked(m_drafts[9][2] == true);
  m_armorEquipped->setChecked(m_drafts[10][2] == true);
  const auto& key = m_drafts[11][1].get_ref<const std::string&>();
  m_key->setCurrentIndex(int(std::ranges::find(KEYS, key) - KEYS.begin()));
  m_keyState->setCurrentIndex(m_drafts[11].size() > 2 ? n(11, 2) : 0);
  m_keyState->setVisible(m_mz || m_drafts[11].size() > 2);
  ore::script::configureGameScript(*m_script, mz);
  m_script->setText(m_drafts[12][1].get<std::string>());
  m_vehicle->setCurrentIndex(n(13, 1));
  m_tabs->setCurrentIndex(PAGES[m_type]);
  showPage(PAGES[m_type]);
  update();
  m_loading = false;
  return true;
}

void ConditionalForm::showPage(int page) {
  for (size_t i = 0; i < m_pages.size(); ++i) {
    m_pages[i]->setVisible(int(i) == page);
  }
}

void ConditionalForm::update() {
  for (size_t i = 0; i < m_types.size(); ++i) {
    m_types[i]->setChecked(m_type == int(i));
  }

  for (size_t i = 0; i < m_actorTests.size(); ++i) {
    m_actorTests[i]->setChecked(m_actorTest == int(i));
    m_actorTests[i]->setEnabled(m_type == 4);
  }

  for (size_t i = 0; i < m_ids.size(); ++i) {
    auto* id = m_ids[i];
    auto* name = m_names[i];
    id->setVisible(!m_source);
    name->setVisible(m_source);
    if (m_source) {
      name->setText(m_source->controlLabel(id->value(), i != 0));
    }

    const bool enabled = i == 0 ? m_type == 0 : m_type == 1 && (i == 1 || m_variable->isChecked());
    id->setEnabled(enabled);
    name->setEnabled(enabled);
  }

  m_switch->setEnabled(m_type == 0);
  m_constant->setEnabled(m_type == 1);
  m_variable->setEnabled(m_type == 1);
  m_comparison->setEnabled(m_type == 1);
  m_threshold->setEnabled(m_type == 1 && m_constant->isChecked());
  m_letter->setEnabled(m_type == 2);
  m_self->setEnabled(m_type == 2);
  m_timer->setEnabled(m_type == 3);
  m_minutes->setEnabled(m_type == 3);
  m_seconds->setEnabled(m_type == 3);
  const bool hide = !m_source || m_source->hideDisabledValues();
  m_actor.setEnabled(m_type == 4, hide);
  for (size_t i = 0; i < m_actorObjects.size(); ++i) {
    m_actorObjects[i].setEnabled(m_type == 4 && m_actorTest == int(i) + 2, hide);
  }

  m_name->setEnabled(m_type == 4 && m_actorTest == 1);
  m_enemy->setEnabled(m_type == 5);
  m_appeared->setEnabled(m_type == 5);
  m_state->setEnabled(m_type == 5);
  m_enemyState.setEnabled(m_type == 5 && m_state->isChecked(), hide);
  m_character->setEnabled(m_type == 6);
  m_direction->setEnabled(m_type == 6);
  m_vehicle->setEnabled(m_type == 13);
  m_gold->setEnabled(m_type == 7);
  m_goldComparison->setEnabled(m_type == 7);
  m_item.setEnabled(m_type == 8, hide);
  m_weapon.setEnabled(m_type == 9, hide);
  m_weaponEquipped->setEnabled(m_type == 9);
  m_armor.setEnabled(m_type == 10, hide);
  m_armorEquipped->setEnabled(m_type == 10);
  m_key->setEnabled(m_type == 11);
  m_keyState->setEnabled(m_type == 11);
  m_script->setEnabled(m_type == 12);
}

void ConditionalForm::store() {
  if (m_loading) {
    return;
  }

  auto& args = m_drafts[m_type];
  switch (m_type) {
  case 0:
    args[1] = m_ids[0]->value();
    args[2] = m_switch->currentIndex();
    break;
  case 1:
    args[1] = m_ids[1]->value();
    args[2] = m_variable->isChecked() ? 1 : 0;
    args[3] = m_variable->isChecked() ? m_ids[2]->value() : m_threshold->value();
    args[4] = m_comparison->currentIndex();
    break;
  case 2:
    args[1] = std::string(1, char('A' + m_letter->currentIndex()));
    args[2] = m_self->currentIndex();
    break;
  case 3:
    args[1] = 60 * m_minutes->value() + m_seconds->value();
    args[2] = m_timer->currentIndex();
    break;
  case 4:
    args[1] = m_actor.value();
    args[2] = m_actorTest;
    if (m_actorTest == 1) {
      args[3] = std::string(m_name->text());
    } else if (m_actorTest > 1) {
      args[3] = m_actorObjects[m_actorTest - 2].value();
    } else if (args.size() == 4) {
      args.erase(3);
    }

    break;
  case 5:
    args[1] = m_enemy->value() - 1;
    args[2] = m_state->isChecked() ? 1 : 0;
    if (m_state->isChecked()) {
      args[3] = m_enemyState.value();
    } else if (args.size() == 4) {
      args.erase(3);
    }

    break;
  case 6:
    args[1] = m_character->value();
    args[2] = 2 * (m_direction->currentIndex() + 1);
    break;
  case 7:
    args[1] = m_gold->value();
    args[2] = m_goldComparison->currentIndex();
    break;
  case 8:
    args[1] = m_item.value();
    break;
  case 9:
    args[1] = m_weapon.value();
    args[2] = m_weaponEquipped->isChecked();
    break;
  case 10:
    args[1] = m_armor.value();
    args[2] = m_armorEquipped->isChecked();
    break;
  case 11:
    if (m_key->currentIndex() >= 0) {
      args[1] = KEYS[m_key->currentIndex()];
    }

    if (m_keyState->isVisible()) {
      args[2] = m_keyState->currentIndex();
    }

    break;
  case 12:
    args[1] = std::string(m_script->text());
    break;
  case 13:
    args[1] = m_vehicle->currentIndex();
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
