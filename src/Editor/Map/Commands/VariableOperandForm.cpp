#include "Editor/Map/Commands/VariableOperandForm.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/VariableOperandForm.ui.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "glacier/layout/VBoxLayout.hpp"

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

  static constexpr std::array operations{"opSet", "opAdd", "opSub", "opMul", "opDiv", "opMod"};
  static constexpr std::array sources{"useConstant", "useVariable", "useRandom", "useGameData", "useScript"};
  for (size_t i = 0; i < operations.size(); ++i) {
    form.bind(m_operations[i], operations[i]);
  }

  for (size_t i = 0; i < sources.size(); ++i) {
    form.bind(m_sources[i], sources[i]);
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
    m_operations[i]->toggled.connect([this, i](bool checked) {
      if (checked) {
        m_operation = i;
        if (!m_loading) {
          changed.emit();
        }
      }
    });
  }

  for (size_t i = 0; i < sources.size(); ++i) {
    m_sources[i]->toggled.connect([this, i](bool checked) {
      if (checked) {
        select(i);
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

void VariableOperandForm::select(size_t operand) {
  m_operand = operand;
  m_constant->setEnabled(operand == 0);
  m_id->setEnabled(operand == 1);
  m_pick->setEnabled(operand == 1);
  m_minimum->setEnabled(operand == 2);
  m_maximum->setEnabled(operand == 2);
  m_category->setEnabled(operand == 3);
  m_data->setEnabled(operand == 3);
  m_property->setEnabled(operand == 3);
  m_script->setEnabled(operand == 4);
}

void VariableOperandForm::translate(bool mz) {
  const bool loading = m_loading;
  m_loading = true;
  const int index = m_category->currentIndex();
  std::vector<std::string> categories{glacier::tr("Item"),  glacier::tr("Weapon"),    glacier::tr("Armor"), glacier::tr("Actor"),
                                      glacier::tr("Enemy"), glacier::tr("Character"), glacier::tr("Party"), glacier::tr("Other")};
  if (mz || index == 8) {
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
  m_operation = args[2].get<int>();
  select(args[3].get<int>());
  m_operations[m_operation]->setChecked(true);
  m_sources[m_operand]->setChecked(true);
  m_pick->setVisible(named);
  m_id->setVisible(!named);
  m_constant->setValue(m_operand == 0 ? args[4].get<int>() : 0);
  m_id->setValue(m_operand == 1 ? args[4].get<int>() : 1);
  m_minimum->setValue(m_operand == 2 ? args[4].get<int>() : 0);
  m_maximum->setValue(m_operand == 2 ? args[5].get<int>() : 0);
  translate(mz || (m_operand == 3 && args[4] == 8));
  m_category->setCurrentIndex(m_operand == 3 ? args[4].get<int>() : 0);
  m_data->setValue(m_operand == 3 ? args[5].get<int>() : 1);
  m_property->setValue(m_operand == 3 ? args[6].get<int>() : 0);
  ore::script::configureGameScript(*m_script, mz);
  m_script->setText(m_operand == 4 ? args[4].get<std::string>() : std::string{});
  m_loading = false;
}

void VariableOperandForm::write(Json& args) const {
  // Replace only the active operand. Preserve any trailing plugin fields.
  const auto length = [](int mode) {
    return mode == 2 ? 6u : mode == 3 ? 7u : 5u;
  };

  Json next = Json::array({args[0], args[1], m_operation, m_operand});
  switch (m_operand) {
  case 0:
    next.push_back(m_constant->value());
    break;
  case 1:
    next.push_back(m_id->value());
    break;
  case 2:
    next.push_back(m_minimum->value());
    next.push_back(m_maximum->value());
    break;
  case 3:
    next.push_back(m_category->currentIndex());
    next.push_back(m_data->value());
    next.push_back(m_property->value());
    break;
  case 4:
    next.push_back(std::string(m_script->text()));
    break;
  }

  for (size_t i = length(args[3].get<int>()); i < args.size(); ++i) {
    next.push_back(args[i]);
  }

  args = std::move(next);
}
} // namespace editor
