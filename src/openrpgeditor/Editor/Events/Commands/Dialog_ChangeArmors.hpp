#pragma once
#include "Database/EventCommands/ChangeArmors.hpp"
#include "Database/EventCommands/ChangeEnemyHP.hpp"
#include "Database/Troops.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Armor;
struct Dialog_ChangeArmors : EventCommandDialog<ChangeArmorsCommand> {
  Dialog_ChangeArmors() = delete;
  explicit Dialog_ChangeArmors(const std::string& name, const std::shared_ptr<ChangeArmorsCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeArmors", 29, 10) {
    m_armorBox.setup(m_command->item);
    m_operationGroup.setup(static_cast<int>(m_command->operation));
    m_operandGroup.setup(m_command->operandSource, m_command->operand);
    m_includeEquipment = m_command->includeEquipment;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  OperationGroup m_operationGroup;
  OperandGroup m_operandGroup;
  GameObjectBox<ArmorPicker> m_armorBox;
  bool m_includeEquipment{false};
};