#include "Editor/EventCommands/Dialog_Wait.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_Wait::drawContents() {
  GroupBox labelGroupBox(trNOOP("Duration"), "##wait_duration_group", {-1, 0});
  if (labelGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##wait_duration_input", &m_waitDuration, 1, 100, trNOOP("%4d frames (1/60 sec)"))) {
      m_waitDuration = std::clamp(m_waitDuration, 1, 253);
    }
  }
  labelGroupBox.end();
}

void Dialog_Wait::save() { m_command->duration = m_waitDuration; }
