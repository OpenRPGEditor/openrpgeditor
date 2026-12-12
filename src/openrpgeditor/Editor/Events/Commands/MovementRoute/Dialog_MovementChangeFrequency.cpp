#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeFrequency.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "orei18n.hpp"

void Dialog_MovementChangeFrequency::drawContents() {
  GroupBox group(trNOOP("Frequency"), "##frequency_group", {-1, 0});
  if (group.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::EnumCombo<MovementFrequency>("##frequency", m_frequency);
  }
  group.end();
}

void Dialog_MovementChangeFrequency::save() { m_command->frequency = m_frequency; }
