#include "Editor/EventCommands/Dialog_ChangeArmors.hpp"

#include "Database/Armors.hpp"
#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeArmors::drawContents() {
  GroupBox armorGroupBox(trNOOP("Armor"), "##change_armors_item_group", {-1, 0});
  if (armorGroupBox.begin()) {
    ImGui::PushID("##change_armors_item");
    if (ImGui::EllipsesButton(Database::instance()->armorNameAndId(m_item).c_str(), ImVec2{-1, 0})) {
      m_armorPicker = ArmorPicker(Database::instance()->armors->armorList(), m_item);
      m_armorPicker->setOpen(true);
    }
    ImGui::PopID();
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
  m_command->item = m_item;
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->includeEquipment = m_includeEquipment;

  m_command->operand = m_operandGroup.value();
}

void Dialog_ChangeArmors::drawPickers() {
  if (m_armorPicker) {
    if (const auto [closed, confirmed] = m_armorPicker->draw(); closed) {
      if (confirmed) {
        m_item = m_armorPicker->selection();
      }
      m_armorPicker.reset();
    }
  }
}