#include "Editor/Events/Commands/Dialog_ChangeWeapons.hpp"

#include "Database/Database.hpp"
#include "Database/Weapons.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeWeapons::drawContents() {
  GroupBox weaponGroupBox(trNOOP("Weapon"), "##change_weapons_item_group", {-1, 0});
  if (weaponGroupBox.begin()) {
    m_weaponBox.draw();
  }
  weaponGroupBox.end();

  m_operationGroup.draw();

  m_operandGroup.draw();
}

void Dialog_ChangeWeapons::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::BeginDisabled(m_operationGroup.operation() == 0);
  ImGui::Checkbox(trNOOP("Include Equipment"), &m_includeEquipment);
  ImGui::EndDisabled();
}

void Dialog_ChangeWeapons::save() {
  m_command->item = m_weaponBox.id();
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->includeEquipment = m_includeEquipment;

  m_command->operand = m_operandGroup.value();
}
