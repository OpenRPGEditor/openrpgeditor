#include "Editor/Map/Commands/VariableOperandForm.hpp"
#include "Database/EventCommandDraft.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/Globals.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/CommandReference.hpp"
#include "Editor/Map/Commands/TroopMemberChoicesPriv.hpp"
#include "Editor/Map/Commands/VariableOperandForm.ui.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {

namespace {
std::optional<CommandReference::Kind> recordKind(GameDataType type) {
  switch (type) {
  case GameDataType::Item:
    return CommandReference::Kind::Item;
  case GameDataType::Weapon:
    return CommandReference::Kind::Weapon;
  case GameDataType::Armor:
    return CommandReference::Kind::Armor;
  case GameDataType::Actor:
    return CommandReference::Kind::Actor;
  default:
    return std::nullopt;
  }
}
} // namespace

VariableOperandForm::VariableOperandForm(glacier::Widget* parent)
: glacier::Widget(parent) {
  auto* layout = setLayout<glacier::VBoxLayout>();
  layout->setMargins({});
  auto* content = emplaceChild<glacier::JsonLayout>();
  layout->addWidget(content);
  content->factory().registerType<EllipsisButton>("EllipsisButton", "Buttons", "PushButton");
  FormBindings form(*content, "VariableOperandForm");
  if (!form.load<glacier::generated::VARIABLE_OPERAND_FORM>()) {
    return;
  }

  constexpr std::array operations{"opSet", "opAdd", "opSub", "opMul", "opDiv", "opMod"};
  constexpr std::array sources{"useConstant", "useVariable", "useRandom", "useGameData", "useScript"};
  for (size_t i = 0; i < operations.size(); ++i) {
    form.bind(m_operations.at(i), operations.at(i));
  }

  for (size_t i = 0; i < sources.size(); ++i) {
    form.bind(m_sources.at(i), sources.at(i));
  }

  form.bind(m_constant, "constant");
  form.bind(m_id, "operandId");
  form.bind(m_minimum, "minimum");
  form.bind(m_maximum, "maximum");
  form.bind(m_category, "category");
  form.bind(m_target, "dataTarget");
  form.bind(m_data, "dataId");
  form.bind(m_dataPicker, "dataIdPicker");
  form.bind(m_source, "dataSource");
  form.bind(m_property, "propertyId");
  form.bind(m_script, "expression");
  form.bind(m_pick, "chooseVariable");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_dataPicker->setSizePolicy(glacier::SizePolicy::ignored());
  m_script->setSizePolicy(glacier::SizePolicy::ignored());
  for (auto* spin : {m_constant, m_minimum, m_maximum}) {
    spin->setRange(-99999999, 99999999);
  }

  m_id->setRange(1, ObjectLimits::UNLIMITED);
  m_data->setRange(-1, ObjectLimits::UNLIMITED);
  m_property->setRange(0, 9999);
  for (size_t i = 0; i < operations.size(); ++i) {
    m_operations.at(i)->toggled.connect([this, i](bool checked) {
      if (checked) {
        m_operation = magic_enum::enum_values<VariableControlOperation>().at(i);
        if (!m_loading) {
          changed.emit();
        }
      }
    });
  }

  for (size_t i = 0; i < sources.size(); ++i) {
    m_sources.at(i)->toggled.connect([this, i](bool checked) {
      if (checked) {
        select(magic_enum::enum_values<VariableControlOperand>().at(i));
        if (!m_loading) {
          changed.emit();
        }
      }
    });
  }

  m_dataPicker->clicked.connect([this] {
    chooseData.emit();
  });

  m_pick->clicked.connect([this] {
    chooseVariable.emit();
  });

  auto notify = [this](auto) {
    if (!m_loading) {
      changed.emit();
    }
  };

  for (auto* spin : {m_constant, m_minimum, m_maximum, m_id, m_data, m_property}) {
    spin->valueChanged.connect(notify);
  }

  m_category->currentIndexChanged.connect([this](int index) {
    if (m_loading) {
      return;
    }

    const auto type = magic_enum::enum_cast<GameDataType>(index);
    if (!type || *type == m_type) {
      return;
    }

    auto& previous = m_categories.at(magic_enum::enum_integer(m_type));
    previous.value = m_data->value();
    previous.property = m_property->value();
    showCategory(*type);
    changed.emit();
  });

  m_target->currentIndexChanged.connect([this](int index) {
    if (m_loading || index < 0) {
      return;
    }

    const bool manual = std::cmp_equal(index, m_targets.size());
    m_data->setVisible(manual);
    if (!manual) {
      m_data->setValue(m_targets.at(index));
    }
  });

  m_source->currentIndexChanged.connect([this](int index) {
    if (m_loading || index < 0) {
      return;
    }

    const bool manual = std::cmp_equal(index, m_selectors.size());
    auto* field = usesValue() ? m_data : m_property;
    field->setVisible(manual);
    if (!manual) {
      field->setValue(m_selectors.at(index));
    }
  });

  m_script->textChanged.connect(notify);
}

void VariableOperandForm::select(VariableControlOperand operand) {
  m_operand = operand;
  m_constant->setEnabled(operand == VariableControlOperand::Constant);
  m_id->setEnabled(operand == VariableControlOperand::Variable);
  m_pick->setEnabled(operand == VariableControlOperand::Variable);
  m_minimum->setEnabled(operand == VariableControlOperand::Random);
  m_maximum->setEnabled(operand == VariableControlOperand::Random);
  m_source->setEnabled(operand == VariableControlOperand::Game_Data);
  m_category->setEnabled(operand == VariableControlOperand::Game_Data);
  m_target->setEnabled(operand == VariableControlOperand::Game_Data);
  m_dataPicker->setEnabled(operand == VariableControlOperand::Game_Data);
  m_data->setEnabled(operand == VariableControlOperand::Game_Data);
  m_property->setEnabled(operand == VariableControlOperand::Game_Data);
  m_script->setEnabled(operand == VariableControlOperand::Script);
}

void VariableOperandForm::showCategory(GameDataType type) {
  const bool loading = std::exchange(m_loading, true);
  m_type = type;
  const auto& data = m_categories.at(magic_enum::enum_integer(type));
  m_data->setValue(data.value);
  m_property->setValue(data.property);

  if (!loading) {
    refreshSources();
  }

  m_loading = loading;
}

bool VariableOperandForm::handlePopupEvent(const glacier::render::InputEvent& event) {
  return m_category->handlePopupEvent(event) || m_target->handlePopupEvent(event) || m_source->handlePopupEvent(event);
}

void VariableOperandForm::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  for (auto* combo : {m_category, m_target, m_source}) {
    combo->pollPopupEvents();
    combo->renderPopup(renderer, theme);
  }
}

void VariableOperandForm::hidePopups() {
  m_category->hidePopup();
  m_target->hidePopup();
  m_source->hidePopup();
}

bool VariableOperandForm::usesValue() const {
  return m_type == GameDataType::Other || m_type == GameDataType::Last;
}

void VariableOperandForm::openDataPicker(ObjectPicker& picker, bool grouped) const {
  if (const auto kind = recordKind(m_type)) {
    CommandReference::open(picker, {.kind = *kind}, m_data->value(), grouped);
  }
}

void VariableOperandForm::acceptData(int id) {
  if (const auto kind = recordKind(m_type); kind && CommandReference::contains({.kind = *kind}, id)) {
    m_data->setValue(id);
  }

  refreshRecord();
}

void VariableOperandForm::refreshTargets(int value) {
  m_target->hidePopup();
  m_targets.clear();
  std::vector<std::string> labels;
  const auto add = [&](int id, std::string label) {
    m_targets.push_back(id);
    labels.push_back(std::move(label));
  };

  switch (m_type) {
  case GameDataType::Character: {
    for (auto& [id, label] : m_characters.choices(true)) {
      add(id, std::move(label));
    }

    break;
  }
  case GameDataType::Enemy: {
    labels = troopMemberChoices(m_members);
    for (std::size_t slot = 0; slot < labels.size(); ++slot) {
      m_targets.push_back(static_cast<int>(slot));
    }

    break;
  }
  case GameDataType::Party: {
    constexpr int suggestedMembers = 8;
    for (int slot = 0; slot < suggestedMembers; ++slot) {
      add(slot, glacier::trFormat("Member #{}", slot + 1));
    }

    break;
  }
  default:
    m_target->setVisible(false);
    return;
  }

  // Keep the original numeric editor for custom slots and absent map events.
  labels.push_back(glacier::tr("By ID…"));
  const auto selected = std::ranges::find(m_targets, value);
  m_target->setToolTip(m_type == GameDataType::Party ? glacier::tr("Actor ID") : std::string{});
  m_target->setVisible(true);
  m_target->setItems(std::move(labels));
  m_target->setCurrentIndex(static_cast<int>(selected - m_targets.begin()));
  m_data->setVisible(selected == m_targets.end());
}

void VariableOperandForm::refreshRecord() {
  const auto kind = recordKind(m_type);
  const auto name = kind ? CommandReference::caption({.kind = *kind}, m_data->value()) : std::nullopt;
  m_dataPicker->setVisible(name.has_value());
  m_dataPicker->setText(name.value_or(std::string{}));
  m_dataPicker->setToolTip(name.value_or(std::string{}));
  m_data->setVisible(!usesValue() && !name);
}

void VariableOperandForm::refreshSources() {
  m_source->hidePopup();
  refreshRecord();
  refreshTargets(m_data->value());
  m_property->setVisible(false);
  const int selector = usesValue() ? m_data->value() : m_property->value();
  std::vector<std::string> names;
  m_selectors.clear();
  int index = -1;
  const auto populate = [&]<typename Source> {
    for (const auto source : magic_enum::enum_values<Source>()) {
      const int id = magic_enum::enum_integer(source);
      if constexpr (requires { Source::TP; }) {
        if (!m_mz && source == Source::TP && selector != id) {
          continue;
        }
      }

      if (selector == id) {
        index = static_cast<int>(names.size());
      }

      m_selectors.push_back(id);
      names.push_back(DecodeEnumName(source));
    }
  };

  switch (m_type) {
  case GameDataType::Actor:
    populate.operator()<ActorDataSource>();
    break;
  case GameDataType::Enemy:
    populate.operator()<EnemyDataSource>();
    break;
  case GameDataType::Character:
    populate.operator()<CharacterDataSource>();
    break;
  case GameDataType::Other:
    populate.operator()<OtherDataSource>();
    break;
  case GameDataType::Last:
    populate.operator()<LastDataSource>();
    break;
  default:
    break;
  }

  m_source->setVisible(!names.empty());
  if (!names.empty()) {
    if (index < 0) {
      index = static_cast<int>(names.size());
      m_selectors.push_back(selector);
      names.push_back("#" + std::to_string(selector));
    }

    names.push_back(glacier::tr("By ID…"));
    m_source->setItems(std::move(names));
    m_source->setCurrentIndex(index);
  }
}

void VariableOperandForm::translate(bool mz) {
  m_mz = mz;
  const bool loading = m_loading;
  m_loading = true;
  const int index = magic_enum::enum_integer(m_type);
  std::vector<std::string> categories{glacier::tr("Item"),  glacier::tr("Weapon"),    glacier::tr("Armor"), glacier::tr("Actor"),
                                      glacier::tr("Enemy"), glacier::tr("Character"), glacier::tr("Party"), glacier::tr("Other")};
  if (mz || index == rpgm::EventCommandDraft::LAST_CATEGORY) {
    categories.push_back(glacier::tr("Last"));
  }

  m_category->setItems(std::move(categories));
  m_category->setCurrentIndex(index);
  m_data->setToolTip(glacier::tr("Data ID"));
  m_property->setToolTip(glacier::tr("Property ID"));
  refreshSources();
  m_loading = loading;
}

void VariableOperandForm::load(const ControlVariables& command, bool named, bool mz) {
  m_loading = true;
  m_operation = command.operation;
  select(command.operand);
  m_operations.at(magic_enum::enum_integer(m_operation))->setChecked(true);
  m_sources.at(magic_enum::enum_integer(m_operand))->setChecked(true);
  m_pick->setVisible(named);
  m_id->setVisible(!named);
  m_constant->setValue(command.constant);
  m_id->setValue(m_operand == VariableControlOperand::Variable ? command.variable : 1);
  m_minimum->setValue(command.random.min);
  m_maximum->setValue(command.random.max);
  m_categories = {};
  for (const auto type : {GameDataType::Item, GameDataType::Weapon, GameDataType::Armor, GameDataType::Actor}) {
    m_categories.at(magic_enum::enum_integer(type)).value = 1;
  }

  auto category = GameDataType::Item;
  if (m_operand == VariableControlOperand::Game_Data && magic_enum::enum_contains(command.gameData.type)) {
    category = command.gameData.type;
    m_categories.at(magic_enum::enum_integer(category)) = {.value = command.gameData.value, .property = command.gameData.rawSource};
  }

  showCategory(category);
  translate(mz);
  ore::script::configureGameScript(*m_script, mz);
  m_script->setText(command.script);
  m_loading = false;
}

ControlVariables VariableOperandForm::command() const {
  ControlVariables result;
  result.operation = m_operation;
  result.operand = m_operand;
  switch (m_operand) {
  case VariableControlOperand::Constant:
    result.constant = m_constant->value();
    break;
  case VariableControlOperand::Variable:
    result.variable = m_id->value();
    break;
  case VariableControlOperand::Random:
    result.random = {.min = m_minimum->value(), .max = m_maximum->value()};
    break;
  case VariableControlOperand::Game_Data:
    result.gameData.type = m_type;
    result.gameData.value = m_data->value();
    result.gameData.rawSource = m_property->value();
    break;
  case VariableControlOperand::Script:
    result.script = m_script->text();
    break;
  }

  return result;
}
} // namespace editor
