#include "Editor/Events/Commands/Dialog_ScrollMap.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ScrollMap::drawContents() {
  {
    ImGui::HBoxLayout innerLayout("##scroll_map_inner_layout", {-1, 0}, 0);
    GroupBox directionGroup(trNOOP("Direction"), "##scroll_map_direction_group", {ImGui::GetContentRegionAvail().x * .33f, 0.f});
    if (directionGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo<Direction>("##scroll_map_direction", m_direction, nullptr, {Direction::Retain});
    }
    directionGroup.end();
    GroupBox distanceGroup(trNOOP("Distance"), "##scroll_map_distance_group", {ImGui::GetContentRegionAvail().x * 0.5f, 0.f});
    if (distanceGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::SpinInt("##scroll_map_distance", &m_distance)) {
        m_distance = std::clamp(m_distance, 1, 100);
      }
    }
    distanceGroup.end();
    GroupBox speedGroup(trNOOP("Speed"), "##scroll_map_speed_group", {-1.f, 0.f});
    if (speedGroup.begin()) {
      ImGui::SetNextItemWidth(-1);

      ImGui::EnumCombo<MovementSpeed>("##scrollmap_speed", m_speed);
    }
    speedGroup.end();
  }
}

void Dialog_ScrollMap::save() {
  m_command->direction = static_cast<Direction>(m_direction);
  m_command->distance = m_distance;
  m_command->speed = static_cast<MovementSpeed>(m_speed);
}
