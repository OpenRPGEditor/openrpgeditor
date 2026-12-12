#include "Editor/Events/Commands/Dialog_ChangeBattleBack.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeBattleBack::drawContents() {
  GroupBox operationGroupBox(trNOOP("Battle Background"), "##change_battleback_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout rowLayout("##change_battleback_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      rowLayout.addStretch(.5);
      ImGui::PushID("#battleback_image_selection");
      if (ImGui::EllipsesButton(m_image_2.empty() ? m_image.c_str() : (m_image + " & " + m_image_2).c_str(), ImVec2{-1, 0})) {
        m_imagePicker->setOpen(true);
      }
      ImGui::PopID();
      rowLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
}

void Dialog_ChangeBattleBack::save() {
  m_command->battleBack1Name = m_image;
  m_command->battleBack2Name = m_image_2;
}

void Dialog_ChangeBattleBack::drawPickers() {
  if (const auto [closed, confirmed] = m_imagePicker->draw(); closed) {
    if (confirmed) {
      m_imagePicker->accept();
      m_image = m_imagePicker->selectedImage();
      m_image_2 = m_imagePicker->selectedImage2();
    }
  }
}
