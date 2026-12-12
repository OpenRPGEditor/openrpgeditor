#include "Editor/Events/Commands/Dialog_ShowBalloonIcon.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>
void Dialog_ShowBalloonIcon::drawContents() {
  GroupBox characterGroupBox(trNOOP("Character"), "##show_balloon_icon_character_group_box", {-1, 0});
  if (characterGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##show_balloon_icon_character_combo", Database::instance()->eventNameOrId(m_character).c_str())) {
      const auto currentMap = Database::instance()->mapInfos->currentMap()->map();
      for (int i = -1; i < static_cast<int>(currentMap->events().size()); ++i) {
        const auto selected = i == m_character;
        if (i > 0 && !currentMap->event(i)) {
          continue;
        }

        if (ImGui::Selectable(Database::instance()->eventNameOrId(i).c_str(), selected)) {
          m_character = i;
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  characterGroupBox.end();
  GroupBox balloonGroupBox(trNOOP("Balloon Icon"), "##show_balloon_icon_balloon_group_box", {-1, 0});
  if (balloonGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##show_balloon_icon_balloon_combo", DecodeEnumName(magic_enum::enum_cast<BalloonIcon>(m_balloonIndex).value_or(BalloonIcon::Exclamation)).c_str())) {
      for (const auto balloon : magic_enum::enum_values<BalloonIcon>()) {
        const auto selected = static_cast<int>(balloon) == m_balloonIndex;
        if (ImGui::Selectable(DecodeEnumName(balloon).c_str(), selected)) {
          m_balloonIndex = static_cast<int>(balloon);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  balloonGroupBox.end();
}

void Dialog_ShowBalloonIcon::drawButtonBoxAddons(ImGui::HBoxLayout& layout) { ImGui::Checkbox(trNOOP("Wait for Completion"), &m_waitCompletion); }

void Dialog_ShowBalloonIcon::save() {
  m_command->id = m_character;
  m_command->index = static_cast<BalloonIcon>(m_balloonIndex);
  m_command->waitForCompletion = m_waitCompletion;
}
