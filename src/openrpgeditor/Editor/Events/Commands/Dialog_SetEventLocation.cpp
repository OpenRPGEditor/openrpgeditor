#include "Editor/Events/Commands/Dialog_SetEventLocation.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_SetEventLocation::drawContents() {
  GroupBox eventGroup(trNOOP("Event"), "##set_event_location_event_group", {-1, 0});
  if (eventGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##set_event_location_event_list", Database::instance()->eventNameOrId(m_event).c_str())) {
      for (int i = 0; i < Database::instance()->mapInfos->currentMap()->map()->events().size(); ++i) {
        if (i > 0 && !Database::instance()->mapInfos->currentMap()->map()->event(i)) {
          continue;
        }

        if (ImGui::Selectable(Database::instance()->eventNameOrId(i).c_str(), i == m_event)) {
          m_event = i;
        }

        if (i == m_event) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  eventGroup.end();
  m_locationGroup.draw();
  GroupBox directionGroup(trNOOP("Direction"), "##set_event_location_direction", {ImGui::GetContentRegionAvail().x, 0});
  if (directionGroup.begin()) {
    ImGui::PushItemWidth(-1);
    if (ImGui::BeginCombo("##direction_selection", DecodeEnumName(magic_enum::enum_cast<Direction>(m_direction).value_or(Direction::Retain)).c_str())) {
      for (auto& direction : magic_enum::enum_values<Direction>()) {
        bool selected = m_direction == static_cast<int>(direction);
        if (ImGui::Selectable(DecodeEnumName(direction).c_str(), selected)) {
          m_direction = static_cast<int>(direction);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  directionGroup.end();
}

void Dialog_SetEventLocation::save() {
  m_command->mode = static_cast<TransferMode>(m_locationGroup.type());
  m_command->event = m_event;
  m_command->x = m_locationGroup.x();
  m_command->y = m_locationGroup.y();
  m_command->direction = static_cast<Direction>(m_direction);
}
