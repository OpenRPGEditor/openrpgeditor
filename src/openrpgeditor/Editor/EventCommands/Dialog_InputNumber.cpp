#include "Editor/EventCommands/Dialog_InputNumber.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_InputNumber::drawContents() {
  GroupBox variableGroupBox(trNOOP("Variable"), "##input_number_variable_group_box", {-1, 0});
  if (variableGroupBox.begin()) {
    if (ImGui::EllipsesButton(Database::instance()->variableNameAndId(m_variable).c_str(), {-1, 0})) {
      m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variable);
      m_variablePicker->setOpen(true);
    }
  }
  variableGroupBox.end();
  GroupBox digitsGroupBox(trNOOP("Digits"), "##input_number_digits_group_box", {-1, 0});
  if (digitsGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##input_number_digits", &m_digits)) {
      m_digits = std::clamp(m_digits, 1, 9);
    }
  }
  digitsGroupBox.end();
}

void Dialog_InputNumber::save() {
  m_command->variable = m_variable;
  m_command->digits = m_digits;
}

void Dialog_InputNumber::drawPickers() {
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variable = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
}