#pragma once
#include "Database/EventCommands/ChangeWeapons.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperandGroup.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Weapon;
struct Dialog_ChangeWeapons : EventCommandDialog<ChangeWeaponsCommand> {
  Dialog_ChangeWeapons() = delete;
  explicit Dialog_ChangeWeapons(const std::string& name, const std::shared_ptr<ChangeWeaponsCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeWeapons", 29, 10) {
    m_weaponBox.setup(m_command->item);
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
  GameObjectBox<WeaponPicker> m_weaponBox;
  bool m_includeEquipment{false};
};