#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeParameter.hpp"

struct Dialog_ChangeParameter : EventCommandDialog<ChangeParameterCommand> {
  Dialog_ChangeParameter() = delete;
  explicit Dialog_ChangeParameter(const std::string& name, const std::shared_ptr<ChangeParameterCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeParameter", 29, 13) {
    m_comparison = static_cast<int>(m_command->comparison);
    m_quantityOp = static_cast<int>(m_command->quantityOp);
    m_quantitySource = static_cast<int>(m_command->quantitySource);
    m_parameterSource = static_cast<int>(m_command->param);

    if (m_command->comparison == ActorComparisonSource::Variable)
      m_value_var = m_command->value;
    else
      m_value = m_command->value;

    if (m_command->quantitySource == QuantityChangeSource::Variable)
      m_quantityVar = m_command->quantity;
    else
      m_quantity = m_command->quantity;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_comparison;
  int m_value{1};
  int m_value_var{1};
  int m_quantityOp;
  int m_quantitySource;
  int m_quantity{1};
  int m_quantityVar{1};
  bool m_isOperand{false};
  int m_parameterSource;

  std::optional<ActorPicker> m_actorPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
  std::tuple<bool, bool> m_result;
};