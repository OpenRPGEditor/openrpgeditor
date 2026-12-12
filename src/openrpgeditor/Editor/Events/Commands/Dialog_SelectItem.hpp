#pragma once
#include "Database/EventCommands/InputNumber.hpp"
#include "Database/EventCommands/SelectItem.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_SelectItem : EventCommandDialog<SelectItemCommand> {
  Dialog_SelectItem() = delete;
  explicit Dialog_SelectItem(const std::string& name, const std::shared_ptr<SelectItemCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SelectItem", 30, 7) {
    m_variableBox.setup(m_command->item);
    m_type = static_cast<int>(m_command->type);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  GameVariableBox m_variableBox;
  int m_type;
};