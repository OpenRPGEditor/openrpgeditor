#include "Editor/Events/Commands/Groups/DurationGroup.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include "orei18n.hpp"

#include <algorithm>

DurationGroup::DurationGroup(const bool hasWait, const int maximum)
: DurationGroup(hasWait, maximum, trNOOP("%d frames (1/60 sec)")) {}

DurationGroup::DurationGroup(const bool hasWait, const int maximum, std::string format)
: m_hasWait(hasWait)
, m_maximum(maximum)
, m_format(std::move(format)) {}

void DurationGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Duration"), "##duration_group", {-1, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##duration_layout", {-1, 0});
    // The spin box takes whatever the check box doesn't need, so it adapts to the label in every language
    ImGui::SetNextItemWidth(m_hasWait ? layout.addWidget(1.f) : -1.f);
    if (ImGui::SpinInt("##duration", &m_duration, 1, 100, m_format.c_str())) {
      m_duration = std::clamp(m_duration, 1, m_maximum);
    }
    if (m_hasWait) {
      ImGui::Checkbox(trNOOP("Wait for Completion"), &m_waitForCompletion);
    }
  }
  group.end();
  ImGui::PopID();
}
