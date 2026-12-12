#include "Editor/Events/Commands/Dialog_InputNumber.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_InputNumber::drawContents() {
  GroupBox variableGroupBox(trNOOP("Variable"), "##input_number_variable_group_box", {-1, 0});
  if (variableGroupBox.begin()) {
    m_variableBox.draw();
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
  m_command->variable = m_variableBox.id();
  m_command->digits = m_digits;
}
