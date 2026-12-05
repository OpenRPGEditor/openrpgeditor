#pragma once
#include "Database/EventCommands/InputNumber.hpp"
#include "Database/EventCommands/SelectItem.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_SelectItem : EventCommandDialog<SelectItemCommand> {
  Dialog_SelectItem() = delete;
  explicit Dialog_SelectItem(const std::string& name, const std::shared_ptr<SelectItemCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SelectItem", 30, 7) {
    m_variable = m_command->item;
    m_type = static_cast<int>(m_command->type);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_variable;
  int m_type;

  std::optional<VariableSwitchPicker> m_variablePicker;
};