#pragma once
#include "Database/EventCommands/ChangeItems.hpp"
#include "Database/Items.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ChangeItems : EventCommandDialog<ChangeItemsCommand> {
  Dialog_ChangeItems() = delete;
  explicit Dialog_ChangeItems(const std::string& name, const std::shared_ptr<ChangeItemsCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeItems", 29, 10) {
    m_item = static_cast<int>(m_command->item);
    m_operation = static_cast<int>(m_command->operation);
    m_operandSource = static_cast<int>(m_command->operandSource);

    if (m_command->operandSource == QuantityChangeSource::Variable)
      m_quantityVar = m_command->operand;
    else
      m_quantity = m_command->operand;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_item;
  int m_operation;
  int m_operandSource;
  int m_quantity{1};
  int m_quantityVar{1};
  bool m_includeEquipment{false};

  std::optional<ItemPicker> m_itemPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
  std::tuple<bool, bool> result;
};