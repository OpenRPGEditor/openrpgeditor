#include "Editor/EventCommands/Dialog_ChangeGold.hpp"

#include "Database/Database.hpp"
#include "imgui.h"
#include <tuple>

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include "Database/Database.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeGold::drawContents() {
  GroupBox operationGroupBox(trNOOP("Operation"), "##change_exp_operation_group", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout expOperationLayout("##change_exp_operation_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      expOperationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Increase"), &m_operation, 0);
      expOperationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Decrease"), &m_operation, 1);
      expOperationLayout.addStretch(0.33f);
    }
  }
  operationGroupBox.end();
  GroupBox operandGroupBox(trNOOP("Operand"), "##change_exp_operand", {-1, 0});
  if (operandGroupBox.begin()) {
    {
      ImGui::HBoxLayout expOperandLayout("##change_exp_operand_horizontal", {-1, -1});
      {
        ImGui::VBoxLayout operandRadiosLayout("##change_exp_operand_radios", {-1, -1});
        ImGui::RadioButton(trNOOP("Constant"), &m_operandSource, 0);
        ImGui::RadioButton(trNOOP("Variable"), &m_operandSource, 1);
      }
      expOperandLayout.addStretch();
      {
        ImGui::VBoxLayout operandInputsLayout("##change_gold_operand_inputs", {-1, -1});
        ImGui::BeginDisabled(m_operandSource != 0);
        ImGui::SetNextItemWidth(-1);
        ImGui::SpinInt("##change_gold_constant_input", &m_constant, 1, 100, m_operandSource == 0 ? nullptr : "");
        ImGui::EndDisabled();

        ImGui::BeginDisabled(m_operandSource != 1);
        const std::string text = m_operandSource != 1 ? "##change_gold_variable_empty" : Database::instance()->variableNameOrId(m_variable);
        ImGui::PushID("##change_gold_variable_input");
        if (ImGui::EllipsesButton(text.c_str(), ImVec2{-1, 0})) {
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variable);
          m_variablePicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();
      }
    }
  }
  operandGroupBox.end();
}

void Dialog_ChangeGold::save() {
  m_command->operation = static_cast<QuantityChangeOp>(m_operation);
  m_command->operandSource = static_cast<QuantityChangeSource>(m_operandSource);
  if (m_command->operandSource == QuantityChangeSource::Constant) {
    m_command->operand = m_constant;
  } else {
    m_command->operand = m_variable;
  }
}

void Dialog_ChangeGold::drawPickers() {
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variable = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
}