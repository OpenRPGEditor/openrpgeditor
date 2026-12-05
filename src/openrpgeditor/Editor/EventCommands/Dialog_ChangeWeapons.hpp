#pragma once
#include "Database/EventCommands/ChangeWeapons.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Weapon;
struct Dialog_ChangeWeapons : EventCommandDialog<ChangeWeaponsCommand> {
  Dialog_ChangeWeapons() = delete;
  explicit Dialog_ChangeWeapons(const std::string& name, const std::shared_ptr<ChangeWeaponsCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeWeapons", 29, 10) {
    m_item = m_command->item;
    m_operation = static_cast<int>(m_command->operation);
    m_operandSource = static_cast<int>(m_command->operandSource);
    m_includeEquipment = m_command->includeEquipment;

    if (m_command->operandSource == QuantityChangeSource::Variable)
      m_quantityVar = m_command->operand;
    else
      m_quantity = m_command->operand;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_item;
  int m_operation;
  int m_operandSource;
  int m_quantity{1};
  int m_quantityVar{1};
  bool m_includeEquipment{false};

  std::optional<WeaponPicker> m_weaponPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};