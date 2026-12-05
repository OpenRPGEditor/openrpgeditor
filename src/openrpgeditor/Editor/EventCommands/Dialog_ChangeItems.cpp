#include "Editor/EventCommands/Dialog_ChangeItems.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeItems::drawContents() {
  GroupBox itemGroupBox(trNOOP("Item"), "##change_items_item_group", {-1, 0});
  if (itemGroupBox.begin()) {
    ImGui::PushID("##change_items_item");
    if (ImGui::EllipsesButton(Database::instance()->itemNameAndId(m_item).c_str(), ImVec2{-1, 0})) {
      m_itemPicker = ItemPicker(Database::instance()->items->items(), m_item);
      m_itemPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  itemGroupBox.end();

  GroupBox operationGroupBox(trNOOP("Operation"), "##change_items_operation_group", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout operationLayout("##change_items_operation_layout", {ImGui::GetContentRegionAvail().x, -1});
      operationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Increase"), &m_operation, 0);
      operationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Decrease"), &m_operation, 1);
      operationLayout.addStretch(0.33f);
    }
  }
  operationGroupBox.end();

  GroupBox operandroupBox(trNOOP("Operand"), "##change_items_operand_group", {-1, 0});
  if (operandroupBox.begin()) {
    {
      ImGui::HBoxLayout operandLayout("##change_items_operand_layout");
      {
        ImGui::VBoxLayout operandSourceLayout("##change_items_operand_source");
        ImGui::RadioButton(trNOOP("Constant"), &m_operandSource, 0);
        ImGui::RadioButton(trNOOP("Variable"), &m_operandSource, 1);
      }
      {
        ImGui::VBoxLayout operandValueLayout("##change_items_operand_value");
        ImGui::BeginDisabled(m_operandSource != 0);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SpinInt("###change_items_constant", &m_quantity, 1, 100, m_operandSource == 0 ? nullptr : "")) {
          m_quantity = std::clamp(m_quantity, 1, 9999);
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(m_operandSource != 1);
        ImGui::PushID("###change_items_quant_var");
        if (ImGui::EllipsesButton(m_operandSource == 1 ? Database::instance()->variableNameAndId(m_quantityVar).c_str() : "", ImVec2{-1, 0})) {
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_quantityVar);
          m_variablePicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();
      }
    }
  }
  operandroupBox.end();
}

void Dialog_ChangeItems::save() {
  m_command->item = m_item;
  m_command->operation = static_cast<QuantityChangeOp>(m_operation);
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandSource);

  if (m_command->operandSource == QuantityChangeSource::Variable)
    m_command->operand = m_quantityVar;
  else
    m_command->operand = m_quantity;
}

void Dialog_ChangeItems::drawPickers() {
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_quantityVar = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }

  if (m_itemPicker) {
    if (const auto [closed, confirmed] = m_itemPicker->draw(); closed) {
      if (confirmed) {
        m_item = m_itemPicker->selection();
      }
      m_itemPicker.reset();
    }
  }
}