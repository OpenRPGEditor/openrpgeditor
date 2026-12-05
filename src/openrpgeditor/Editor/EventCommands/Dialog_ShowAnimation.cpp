#include "Editor/EventCommands/Dialog_ShowAnimation.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ShowAnimation::drawContents() {
  GroupBox characterGroupBox(trNOOP("Character"), "##show_animation_character_group", {-1, 0});
  if (characterGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##show_animation_character_combo", Database::instance()->eventNameOrId(m_character).c_str())) {
      const auto currentMap = Database::instance()->mapInfos->currentMap();
      for (int i = -1; i < static_cast<int>(currentMap->map()->events().size()); ++i) {
        if (i > 0 && !currentMap->event(i)) {
          continue;
        }
        const auto name = Database::instance()->eventNameOrId(i);
        const auto selected = m_character == i;
        if (ImGui::Selectable(name.c_str(), selected)) {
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
  GroupBox animationGroupBox(trNOOP("Animation"), "##show_animation_animation_group", {-1, 0});
  if (animationGroupBox.begin()) {
    if (ImGui::EllipsesButton(Database::instance()->animationNameAndId(m_animation).c_str(), {-1, 0})) {
      m_animationPicker.emplace(Database::instance()->animations->animations(), m_animation);
      m_animationPicker->setOpen(true);
    }
  }
  animationGroupBox.end();
}

void Dialog_ShowAnimation::drawButtonBoxAddons(ImGui::HBoxLayout& layout) { ImGui::Checkbox(trNOOP("Wait for Completion"), &m_waitCompletion); }

void Dialog_ShowAnimation::save() {
  m_command->character = m_character;
  m_command->animation = m_animation;
  m_command->waitForCompletion = m_waitCompletion;
}

void Dialog_ShowAnimation::drawPickers() {
  if (m_animationPicker) {
    if (const auto [closed, confirmed] = m_animationPicker->draw(); closed) {
      if (confirmed) {
        m_animation = m_animationPicker->selection();
      }
      m_animationPicker.reset();
    }
  }
}