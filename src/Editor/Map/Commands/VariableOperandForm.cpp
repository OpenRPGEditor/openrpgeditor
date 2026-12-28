#include "Editor/Map/Commands/VariableOperandForm.hpp"
#include "Database/EventCommandDraft.hpp"
#include "Database/Globals.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/VariableOperandForm.ui.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include <array>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>

namespace editor {
using Json = nlohmann::ordered_json;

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
  form.bind(m_data, "dataId");
  form.bind(m_property, "propertyId");
  form.bind(m_script, "expression");
  form.bind(m_pick, "chooseVariable");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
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
        m_operation = static_cast<VariableControlOperation>(i);
        if (!m_loading) {
          changed.emit();
        }
      }
    });
  }

  for (size_t i = 0; i < sources.size(); ++i) {
    m_sources.at(i)->toggled.connect([this, i](bool checked) {
      if (checked) {
        select(static_cast<VariableControlOperand>(i));
        if (!m_loading) {
          changed.emit();
        }
      }
    });
  }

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

  m_category->currentIndexChanged.connect(notify);
  m_script->textChanged.connect(notify);
}

void VariableOperandForm::select(VariableControlOperand operand) {
  m_operand = operand;
  m_constant->setEnabled(operand == VariableControlOperand::Constant);
  m_id->setEnabled(operand == VariableControlOperand::Variable);
  m_pick->setEnabled(operand == VariableControlOperand::Variable);
  m_minimum->setEnabled(operand == VariableControlOperand::Random);
  m_maximum->setEnabled(operand == VariableControlOperand::Random);
  m_category->setEnabled(operand == VariableControlOperand::Game_Data);
  m_data->setEnabled(operand == VariableControlOperand::Game_Data);
  m_property->setEnabled(operand == VariableControlOperand::Game_Data);
  m_script->setEnabled(operand == VariableControlOperand::Script);
}

void VariableOperandForm::translate(bool mz) {
  const bool loading = m_loading;
  m_loading = true;
  const int index = m_category->currentIndex();
  std::vector<std::string> categories{glacier::tr("Item"),  glacier::tr("Weapon"),    glacier::tr("Armor"), glacier::tr("Actor"),
                                      glacier::tr("Enemy"), glacier::tr("Character"), glacier::tr("Party"), glacier::tr("Other")};
  if (mz || index == rpgm::EventCommandDraft::LAST_CATEGORY) {
    categories.push_back(glacier::tr("Last"));
  }

  m_category->setItems(std::move(categories));
  m_category->setCurrentIndex(index);
  m_data->setToolTip(glacier::tr("Data ID"));
  m_property->setToolTip(glacier::tr("Property ID"));
  m_loading = loading;
}

void VariableOperandForm::load(const Json& args, bool named, bool mz) {
  m_loading = true;
  m_operation = static_cast<VariableControlOperation>(args.at(2).get<int>());
  select(static_cast<VariableControlOperand>(args.at(3).get<int>()));
  m_operations.at(static_cast<std::size_t>(m_operation))->setChecked(true);
  m_sources.at(static_cast<std::size_t>(m_operand))->setChecked(true);
  m_pick->setVisible(named);
  m_id->setVisible(!named);
  m_constant->setValue(m_operand == VariableControlOperand::Constant ? args.at(4).get<int>() : 0);
  m_id->setValue(m_operand == VariableControlOperand::Variable ? args.at(4).get<int>() : 1);
  m_minimum->setValue(m_operand == VariableControlOperand::Random ? args.at(4).get<int>() : 0);
  m_maximum->setValue(m_operand == VariableControlOperand::Random ? args.at(5).get<int>() : 0);
  translate(mz || (m_operand == VariableControlOperand::Game_Data && args.at(4) == rpgm::EventCommandDraft::LAST_CATEGORY));
  m_category->setCurrentIndex(m_operand == VariableControlOperand::Game_Data ? args.at(4).get<int>() : magic_enum::enum_integer(GameDataType::Item));
  m_data->setValue(m_operand == VariableControlOperand::Game_Data ? args.at(5).get<int>() : 1);
  m_property->setValue(m_operand == VariableControlOperand::Game_Data ? args.at(6).get<int>() : 0);
  ore::script::configureGameScript(*m_script, mz);
  m_script->setText(m_operand == VariableControlOperand::Script ? args.at(4).get<std::string>() : std::string{});
  m_loading = false;
}

void VariableOperandForm::write(Json& args) const {
  // Replace only the active operand. Preserve any trailing plugin fields.
  const auto length = [](VariableControlOperand mode) {
    constexpr size_t commonFields = 4;
    if (mode == VariableControlOperand::Random) {
      return commonFields + 2;
    }

    if (mode == VariableControlOperand::Game_Data) {
      return commonFields + 3;
    }

    return commonFields + 1;
  };

  Json next = Json::array({args.at(0), args.at(1), magic_enum::enum_integer(m_operation), magic_enum::enum_integer(m_operand)});
  switch (m_operand) {
  case VariableControlOperand::Constant:
    next.push_back(m_constant->value());
    break;
  case VariableControlOperand::Variable:
    next.push_back(m_id->value());
    break;
  case VariableControlOperand::Random:
    next.push_back(m_minimum->value());
    next.push_back(m_maximum->value());
    break;
  case VariableControlOperand::Game_Data:
    next.push_back(m_category->currentIndex());
    next.push_back(m_data->value());
    next.push_back(m_property->value());
    break;
  case VariableControlOperand::Script:
    next.push_back(std::string(m_script->text()));
    break;
  }

  for (size_t i = length(static_cast<VariableControlOperand>(args.at(3).get<int>())); i < args.size(); ++i) {
    next.push_back(args.at(i));
  }

  args = std::move(next);
}
} // namespace editor
