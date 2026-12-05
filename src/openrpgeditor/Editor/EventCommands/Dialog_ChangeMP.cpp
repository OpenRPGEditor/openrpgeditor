#include "Editor/EventCommands/Dialog_ChangeMP.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeMP::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_mp_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    {
      ImGui::HBoxLayout actorLayout("##change_mp_actor_group_horizontal", {-1, -1});
      {
        ImGui::VBoxLayout actorRadiosLayout("##change_mp_actor_group_radios", {-1, -1});
        ImGui::RadioButton(trNOOP("Fixed"), &m_comparison, 0);
        ImGui::RadioButton(trNOOP("Variable"), &m_comparison, 1);
      }
      actorLayout.addStretch();
      {
        ImGui::VBoxLayout buttonLayout("##change_mp_actor_group_buttons", {-1, -1});
        ImGui::BeginDisabled(m_comparison != 0);
        ImGui::PushID("##change_mp_actor_group_fixed_button");
        if (ImGui::EllipsesButton(m_comparison == 0 ? Database::instance()->actorNameAndId(m_value).c_str() : "", {-1, 0})) {
          m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_value);
          m_actorPicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();
        ImGui::BeginDisabled(m_comparison != 1);
        ImGui::PushID("##change_mp_actor_group_var");
        if (ImGui::EllipsesButton(m_comparison == 1 ? Database::instance()->variableNameAndId(m_value).c_str() : "", {-1, 0})) {
          m_isOperand = false;
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_value);
          m_variablePicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();
      }
    }
  }
  actorGroupBox.end();
  GroupBox operationGroupBox(trNOOP("Operation"), "##change_mp_operation_group", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout operationLayout("##change_mp_operation_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      operationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Increase"), &m_quantityOp, 0);
      operationLayout.addStretch(0.33f);
      ImGui::RadioButton(trNOOP("Decrease"), &m_quantityOp, 1);
      operationLayout.addStretch(0.33f);
    }
  }
  operationGroupBox.end();
  GroupBox operandGroupBox(trNOOP("Operand"), "##change_mp_operand", {-1, 0});
  if (operandGroupBox.begin()) {
    {
      ImGui::HBoxLayout operandLayout("##change_mp_operand_horizontal", {-1, -1});
      {
        ImGui::VBoxLayout operandRadiosLayout("##change_mp_operand_radios", {-1, -1});
        ImGui::RadioButton(trNOOP("Constant"), &m_quantitySource, 0);
        ImGui::RadioButton(std::format("{}##operand", tr("Variable")).c_str(), &m_quantitySource, 1);
      }
      operandLayout.addStretch();
      {
        ImGui::VBoxLayout buttonLayout("##change_mp_operand_buttons", {-1, -1});
        ImGui::BeginDisabled(m_quantitySource != 0);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SpinInt("##change_mp_operand_constant", &m_quantity, 1, 100, m_quantitySource == 0 ? nullptr : "")) {
          m_quantity = std::clamp(m_quantity, 1, 9999);
        }
        ImGui::EndDisabled();

        ImGui::BeginDisabled(m_quantitySource != 1);
        ImGui::PushID("##change_mp_operand_quantity_variable");
        if (ImGui::EllipsesButton(m_quantitySource == 1 ? Database::instance()->variableNameAndId(m_quantityVar).c_str() : "", ImVec2{-1, 0})) {
          m_isOperand = true;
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

void Dialog_ChangeMP::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_comparison);
  m_command->quantityOp = static_cast<QuantityChangeOp>(m_quantityOp);
  m_command->quantitySource = static_cast<QuantityChangeSource>(m_quantitySource);

  if (m_command->comparison == ActorComparisonSource::Variable)
    m_command->value = m_valueVar;
  else
    m_command->value = m_value;

  if (m_command->quantitySource == QuantityChangeSource::Variable)
    m_command->quantity = m_quantityVar;
  else
    m_command->quantity = m_quantity;
}

void Dialog_ChangeMP::drawPickers() {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_value = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        if (m_isOperand) {
          m_quantityVar = m_variablePicker->selection();
        } else {
          m_valueVar = m_variablePicker->selection();
        }
      }
      m_variablePicker.reset();
    }
  }
}
