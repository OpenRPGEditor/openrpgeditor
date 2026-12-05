#include "Editor/EventCommands/Dialog_NameInputProcessing.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_NameInputProcessing::drawPickers() {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
}
void Dialog_NameInputProcessing::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##name_input_processing_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    if (ImGui::EllipsesButton(Database::instance()->actorNameAndId(m_actor).c_str(), ImVec2{-1, 0})) {
      m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
      m_actorPicker->setOpen(true);
    }
  }
  actorGroupBox.end();
  GroupBox maxCharGroupBox(trNOOP("Max characters"), "##name_input_processing_max_char_group", {-1, 0});
  if (maxCharGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##name_input_processing_max_chars", &m_maxChar, 1, 1)) {
      m_maxChar = std::clamp(m_maxChar, 1, 16);
    }
  }
  maxCharGroupBox.end();
}

void Dialog_NameInputProcessing::save() {
  m_command->actorId = m_actor;
  m_command->maxChar = m_maxChar;
}
