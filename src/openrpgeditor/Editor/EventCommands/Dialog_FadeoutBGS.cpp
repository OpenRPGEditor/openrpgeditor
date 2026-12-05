#include "Editor/EventCommands/Dialog_FadeoutBGS.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_FadeoutBGS::drawContents() {
  GroupBox durationGroup(trNOOP("Duration"), "##fadeout_bgm_duration_group", {-1, 0});
  if (durationGroup.begin()) {
    ImGui::HBoxLayout durationLayout("##fadeout_bgs_duration_layout", {ImGui::GetContentRegionAvail().x, 0});
    ImGui::SetNextItemWidth(durationLayout.addWidget(1.f));
    if (ImGui::SpinInt("##fadeout_bgm_input", &m_duration)) {
      m_duration = std::clamp(m_duration, 1, 999);
    }
    ImGui::TextUnformatted(trNOOP("seconds"));
  }
  durationGroup.end();
}

void Dialog_FadeoutBGS::save() { m_command->duration = m_duration; }
