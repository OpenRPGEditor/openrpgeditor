#include "Editor/EventCommands/Groups/OperandGroup.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <orei18n.hpp>

#include <algorithm>

OperandGroup::OperandGroup(const int minimum, const int maximum)
: m_minimum(minimum)
, m_maximum(maximum)
, m_constant(minimum) {}

void OperandGroup::setup(const Type type, const int value) {
  m_type = static_cast<int>(type);
  if (type == Type::Constant) {
    m_constant = value;
  } else {
    m_variable = value;
  }
}

void OperandGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Operand"), "##operand_group", {-1, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##operand_layout", {-1, -1});
    {
      ImGui::VBoxLayout radiosLayout("##operand_radios", {-1, -1});
      ImGui::RadioButton(trNOOP("Constant"), &m_type, 0);
      ImGui::RadioButton(trNOOP("Variable"), &m_type, 1);
    }
    layout.addStretch();
    {
      ImGui::VBoxLayout inputsLayout("##operand_inputs", {-1, -1});
      ImGui::BeginDisabled(m_type != 0);
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##operand_constant", &m_constant, 1, 100, m_type == 0 ? nullptr : "")) {
        m_constant = std::clamp(m_constant, m_minimum, m_maximum);
      }
      ImGui::EndDisabled();

      ImGui::BeginDisabled(m_type != 1);
      ImGui::PushID("##operand_variable");
      if (ImGui::EllipsesButton(m_type == 1 ? Database::instance()->variableNameAndId(m_variable).c_str() : "", {-1, 0})) {
        m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variable);
        m_variablePicker->setOpen(true);
      }
      ImGui::PopID();
      ImGui::EndDisabled();
    }
  }
  group.end();

  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variable = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
  ImGui::PopID();
}
