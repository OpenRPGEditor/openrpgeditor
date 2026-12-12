#include "Editor/Events/Commands/Dialog_Label.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_Label::drawContents() {
  GroupBox labelGroupBox(trNOOP("Label Name"), "##label_label_group", {-1, 0});
  if (labelGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##label_input", &m_label);
  }
  labelGroupBox.end();
}

void Dialog_Label::save() { m_command->label = m_label; }
