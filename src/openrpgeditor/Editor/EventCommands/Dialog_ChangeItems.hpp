#pragma once
#include "Database/EventCommands/ChangeItems.hpp"
#include "Database/Items.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperandGroup.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"

struct Dialog_ChangeItems : EventCommandDialog<ChangeItemsCommand> {
  Dialog_ChangeItems() = delete;
  explicit Dialog_ChangeItems(const std::string& name, const std::shared_ptr<ChangeItemsCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeItems", 29, 10) {
    m_item = static_cast<int>(m_command->item);
    m_operationGroup.setup(static_cast<int>(m_command->operation));
    m_operandGroup.setup(m_command->operandSource, m_command->operand);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup;
  int m_item;
  bool m_includeEquipment{false};

  std::optional<ItemPicker> m_itemPicker;
  std::tuple<bool, bool> result;
};