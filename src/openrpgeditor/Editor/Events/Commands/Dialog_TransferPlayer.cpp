#include "Editor/Events/Commands/Dialog_TransferPlayer.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_TransferPlayer::drawContents() {
  m_locationGroup.draw();
  GroupBox directionGroup(trNOOP("Direction"), "##transfer_player_direction", {ImGui::GetContentRegionAvail().x * 0.5f, 0});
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
  ImGui::SameLine();
  GroupBox fadeGroup(trNOOP("Fade"), "##transfer_player_fade", {ImGui::GetContentRegionAvail().x, 0});
  if (fadeGroup.begin()) {
    ImGui::PushItemWidth(-1);
    if (ImGui::BeginCombo("##fade_selection", DecodeEnumName(magic_enum::enum_cast<Fade>(m_fade).value_or(Fade::Black)).c_str())) {
      for (auto& fade : magic_enum::enum_values<Fade>()) {
        bool selected = m_fade == static_cast<int>(fade);
        if (ImGui::Selectable(DecodeEnumName(fade).c_str(), selected)) {
          m_fade = static_cast<int>(fade);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  fadeGroup.end();
}

void Dialog_TransferPlayer::save() {
  m_command->mode = static_cast<TransferMode>(m_locationGroup.type());
  m_command->mapId = m_locationGroup.mapId();
  m_command->x = m_locationGroup.x();
  m_command->y = m_locationGroup.y();
  m_command->direction = static_cast<Direction>(m_direction);
  m_command->fade = static_cast<Fade>(m_fade);
}
