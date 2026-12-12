#include "Editor/Events/Commands/Dialog_ChangeArmors.hpp"

#include "Database/Armors.hpp"
#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeArmors::drawContents() {
  GroupBox armorGroupBox(trNOOP("Armor"), "##change_armors_item_group", {-1, 0});
  if (armorGroupBox.begin()) {
    m_armorBox.draw();
  }
  armorGroupBox.end();

  m_operationGroup.draw();

  m_operandGroup.draw();
}

void Dialog_ChangeArmors::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::BeginDisabled(m_operationGroup.operation() == 0);
  ImGui::Checkbox(trNOOP("Include Equipment"), &m_includeEquipment);
  ImGui::EndDisabled();
}

void Dialog_ChangeArmors::save() {
  m_command->item = m_armorBox.id();
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->includeEquipment = m_includeEquipment;

  m_command->operand = m_operandGroup.value();
}
