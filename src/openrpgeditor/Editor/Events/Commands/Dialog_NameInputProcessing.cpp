#include "Editor/Events/Commands/Dialog_NameInputProcessing.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>
void Dialog_NameInputProcessing::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##name_input_processing_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    m_actorBox.draw();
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
  m_command->actorId = m_actorBox.id();
  m_command->maxChar = m_maxChar;
}
