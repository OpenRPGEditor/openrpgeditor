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

  GroupBox operationGroupBox(trNOOP("Operation"), "##change_armors_operation_group", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout operationLayout("##change_armors_operation_group_layout", {ImGui::GetContentRegionAvail().x, -1});
      operationLayout.addStretch(.33);
      ImGui::RadioButton("Increase", &m_operation, 0);
      operationLayout.addStretch(.33);
      ImGui::RadioButton("Decrease", &m_operation, 1);
      operationLayout.addStretch(.33);
    }
  }
  operationGroupBox.end();

  GroupBox operandGroupBox(trNOOP("Operand"), "##change_armors_operand_group", {-1, 0});
  if (operandGroupBox.begin()) {
    {
      ImGui::HBoxLayout operandLayout("##change_armors_operand_group_layout", {ImGui::GetContentRegionAvail().x, -1});
      {
        ImGui::VBoxLayout operandSourceLayout("##change_armors_operand_source", {-1, -1});
        ImGui::RadioButton(trNOOP("Constant"), &m_operandSource, 0);
        ImGui::RadioButton(trNOOP("Variable"), &m_operandSource, 1);
      }
      {
        ImGui::VBoxLayout operandValueLayout("##change_armors_operand_value", {-1, -1});
        ImGui::BeginDisabled(m_operandSource != 0);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SpinInt("##change_armors_constant", &m_quantity, 1, 100, m_operandSource == 0 ? nullptr : "")) {
          m_quantity = std::clamp(m_quantity, 1, 9999);
        }
        ImGui::EndDisabled();

        ImGui::BeginDisabled(m_operandSource != 1);
        ImGui::PushID("##change_armors_quant_var");
        if (ImGui::EllipsesButton(m_operandSource == 1 ? Database::instance()->variableNameAndId(m_quantityVar).c_str() : "", ImVec2{-1, 0})) {
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_quantityVar);
          m_variablePicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();
      }
    }
  }
  operandGroupBox.end();
}

void Dialog_ChangeArmors::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  ImGui::BeginDisabled(m_operation == 0);
  ImGui::Checkbox(trNOOP("Include Equipment"), &m_includeEquipment);
  ImGui::EndDisabled();
}

void Dialog_ChangeArmors::save() {
  m_command->item = m_item;
  m_command->operation = static_cast<QuantityChangeOp>(m_operation);
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandSource);
  m_command->includeEquipment = m_includeEquipment;

  if (m_command->operandSource == QuantityChangeSource::Variable)
    m_command->operand = m_quantityVar;
  else
    m_command->operand = m_quantity;
}

void Dialog_ChangeArmors::drawPickers() {
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_quantityVar = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }

  if (m_armorPicker) {
    if (const auto [closed, confirmed] = m_armorPicker->draw(); closed) {
      if (confirmed) {
        m_item = m_armorPicker->selection();
      }
      m_armorPicker.reset();
    }
  }
}