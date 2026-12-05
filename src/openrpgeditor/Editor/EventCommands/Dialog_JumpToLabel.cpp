#include "Editor/EventCommands/Dialog_JumpToLabel.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_JumpToLabel::drawContents() {
  GroupBox labelGroupBox(trNOOP("Label Name"), "##jump_to_label_label_group", {-1, 0});
  if (labelGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##label_input", &m_label);
  }
  labelGroupBox.end();
}

void Dialog_JumpToLabel::save() { m_command->label = m_label; }
