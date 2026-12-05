#include "Editor/EventCommands/Dialog_ControlSwitches.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "Editor/Log.hpp"
#include <imgui.h>
#include <imgui_internal.h>

void Dialog_ControlSwitches::drawContents() {
  GroupBox switchGroup(trNOOP("Switch"), "##control_switches_switch_group", {-1, 0});
  if (switchGroup.begin()) {
    {
      ImGui::HBoxLayout switchLayout("##control_switches_switch_group_layout", {-1, 0}, 0);
      {
        ImGui::VBoxLayout switchLeftLayout("##control_switches_switch_group_layout_left");
        ImGui::RadioButton(trNOOP("Single"), &m_operation, 0);
        ImGui::RadioButton(trNOOP("Range"), &m_operation, 1);
      }
      {
        ImGui::VBoxLayout switchRightLayout("##control_switches_switch_group_layout_right");
        ImGui::BeginDisabled(m_operation != 0);
        {
          if (ImGui::EllipsesButton(m_operation != 0 ? "##control_switches_switch_empty" : (m_start == 0 ? "" : Database::instance()->switchNameAndId(m_start)).c_str(), ImVec2{-1, 0})) {
            picker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), m_start);
            picker->setOpen(true);
          }
        }
        ImGui::EndDisabled();
        ImGui::BeginChild("##control_switches_switch_range", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                          ImGuiWindowFlags_NoBackground);
        {
          ImGui::BeginDisabled(m_operation != 1);
          {
            ImGui::SetNextItemWidth((ImGui::GetContentRegionAvail().x * .5f) - (ImGui::CalcTextSize("~").x / 2));
            if (ImGui::SpinInt("##control_switches_switch_range_min", &m_rangeMin, 1, 100, m_operation == 1 ? nullptr : "")) {
              m_rangeMin = std::clamp(m_rangeMin, 1, INT_MAX);
            }
            ImGui::SameLine();
            ImGui::Text("~");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (ImGui::SpinInt("##control_switches_switch_range_max", &m_rangeMax, 1, 100, m_operation == 1 ? nullptr : "")) {
              m_rangeMax = std::clamp(m_rangeMax, 1, INT_MAX);
            }
          }
          ImGui::EndDisabled();
        }
        ImGui::EndChild();
      }
    }
  }
  switchGroup.end();
  GroupBox operationGroup(trNOOP("Operation"), "##control_switches_operation_group", {-1, 0});
  if (operationGroup.begin()) {
    {
      ImGui::HBoxLayout operationLayout("##control_switches_operation_group_layout", {ImGui::GetContentRegionAvail().x, -1}, 0);
      operationLayout.addStretch(0.33);
      ImGui::RadioButton(trNOOP("ON"), &m_isDisabled, 0);
      operationLayout.addStretch(0.33);
      ImGui::RadioButton(trNOOP("OFF"), &m_isDisabled, 1);
      operationLayout.addStretch(0.33);
    }
  }
  operationGroup.end();
}

void Dialog_ControlSwitches::save() {
  if (m_operation == 0) {
    m_command->start = m_start;
    m_command->end = m_end;
  } else {
    m_command->start = m_rangeMin;
    m_command->end = m_rangeMax;
  }
  m_command->turnOff = static_cast<ValueControl>(m_isDisabled);
}

void Dialog_ControlSwitches::drawPickers() {
  if (picker) {
    if (const auto [closed, confirmed] = picker->draw(); closed) {
      if (confirmed) {
        m_start = picker->selection();
        m_end = picker->selection();
      }
      picker.reset();
    }
  }
}