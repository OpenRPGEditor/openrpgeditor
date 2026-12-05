#include "Editor/EventCommands/Dialog_ChangeWeapons.hpp"

#include "Database/Database.hpp"
#include "Database/Weapons.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeWeapons::drawContents() {
  GroupBox weaponGroupBox(trNOOP("Weapon"), "##change_weapons_item_group", {-1, 0});
  if (weaponGroupBox.begin()) {
    ImGui::PushID("##change_weapons_item");
    if (ImGui::EllipsesButton(Database::instance()->weaponNameAndId(m_item).c_str(), ImVec2{-1, 0})) {
      m_weaponPicker = WeaponPicker(Database::instance()->weapons->weaponList(), m_item);
      m_weaponPicker->setOpen(true);
    }
    ImGui::PopID();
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
  m_command->item = m_item;
  m_command->operation = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandGroup.type());
  m_command->includeEquipment = m_includeEquipment;

  m_command->operand = m_operandGroup.value();
}

void Dialog_ChangeWeapons::drawPickers() {
  if (m_weaponPicker) {
    if (const auto [closed, confirmed] = m_weaponPicker->draw(); closed) {
      if (confirmed) {
        m_item = m_weaponPicker->selection();
      }
      m_weaponPicker.reset();
    }
  }
}