#include "Editor/Events/Commands/Groups/RangeGroup.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <algorithm>
#include <climits>

void RangeGroup::setup(const int start, const int end) {
  m_isRange = start != end;
  m_single = start;
  m_rangeStart = start;
  m_rangeEnd = end;
}

void RangeGroup::drawPicker() {
  if (!m_picker) {
    return;
  }
  if (const auto [closed, confirmed] = m_picker->draw(); closed) {
    if (confirmed) {
      m_single = m_picker->selection();
    }
    m_picker.reset();
  }
}

void RangeGroup::draw() {
  const bool isSwitch = m_type == VariableSwitchPicker::Type::Switch;
  ImGui::PushID(this);
  GroupBox group(m_title, "##range_group", {-1, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##range_group_layout", {-1, 0}, 0);
    {
      ImGui::VBoxLayout radios("##range_group_radios");
      ImGui::RadioButton(trNOOP("Single"), &m_isRange, 0);
      ImGui::RadioButton(trNOOP("Range"), &m_isRange, 1);
    }
    {
      ImGui::VBoxLayout values("##range_group_values");
      ImGui::BeginDisabled(m_isRange != 0);
      const std::string name = m_isRange != 0 || m_single == 0 ? std::string{} : isSwitch ? Database::instance()->switchNameAndId(m_single) : Database::instance()->variableNameAndId(m_single);
      if (ImGui::EllipsesButton(std::format("{}##range_group_single", name).c_str(), ImVec2{-1, 0})) {
        const auto& list = isSwitch ? Database::instance()->system->switches() : Database::instance()->system->variables();
        m_picker.emplace(m_type, list, m_single);
        m_picker->setOpen(true);
      }
      ImGui::EndDisabled();

      ImGui::BeginChild("##range_group_range", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                        ImGuiWindowFlags_NoBackground);
      ImGui::BeginDisabled(m_isRange != 1);
      ImGui::SetNextItemWidth((ImGui::GetContentRegionAvail().x * .5f) - (ImGui::CalcTextSize("~").x / 2));
      if (ImGui::SpinInt("##range_group_start", &m_rangeStart, 1, 100, m_isRange == 1 ? nullptr : "")) {
        m_rangeStart = std::clamp(m_rangeStart, 1, INT_MAX);
      }
      ImGui::SameLine();
      ImGui::TextUnformatted("~");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
      if (ImGui::SpinInt("##range_group_end", &m_rangeEnd, 1, 100, m_isRange == 1 ? nullptr : "")) {
        m_rangeEnd = std::clamp(m_rangeEnd, 1, INT_MAX);
      }
      ImGui::EndDisabled();
      ImGui::EndChild();
    }
  }
  group.end();
  ImGui::PopID();
}
