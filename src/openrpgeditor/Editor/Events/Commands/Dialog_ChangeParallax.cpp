#include "Editor/Events/Commands/Dialog_ChangeParallax.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

void Dialog_ChangeParallax::drawContents() {
  // Parallax Background Image Group
  GroupBox operationGroupBox(trNOOP("Parallax Background Image"), "##change_parallax_layout", {-1, 0});
  if (operationGroupBox.begin()) {
    {
      ImGui::HBoxLayout changeParallaxLayout("##change_parallax_group_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      changeParallaxLayout.addStretch(.5);
      ImGui::PushID("#parallax_image_selection");
      if (ImGui::EllipsesButton(m_image.c_str(), ImVec2{-1, 0})) {
        if (!m_imagePicker) {
          m_imagePicker.emplace(ImagePicker::PickerMode::Parallax, m_image);
        }
        m_imagePicker->setImageInfo(m_image);
        m_imagePicker->setOpen(true);
      }
      ImGui::PopID();
      changeParallaxLayout.addStretch(.5);
    }
  }
  operationGroupBox.end();
  // Loop Horizontally Group
  GroupBox loopHorzGroup(trNOOP("Loop Horizontally"), "##loop_horz_layout", {-1, 0}, &m_loopHorizontally);
  if (loopHorzGroup.begin()) {
    {
      ImGui::HBoxLayout loopLayout("##loop_horizontal", {ImGui::GetContentRegionAvail().x, -1});
      loopLayout.addStretch(.5);
      ImGui::BeginChild("##loop_horz_child", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                        ImGuiWindowFlags_NoBackground);
      {
        ImGui::SetNextItemWidth(-1);
        ImGui::BeginDisabled(!m_loopHorizontally);
        if (ImGui::SpinInt("##parallax_x", &m_scrollX, 1, 100, m_loopHorizontally ? nullptr : "")) {
          m_scrollX = std::clamp(m_scrollX, -32, 32);
        }
        ImGui::EndDisabled();
      }
      ImGui::EndChild();
      loopLayout.addStretch(.5);
    }
  }
  loopHorzGroup.end();
  // Loop Vertically Group
  GroupBox loopVertGroup(trNOOP("Loop Vertically"), "##loop_vert_layout", {-1, 0}, &m_loopVertically);
  if (loopVertGroup.begin()) {
    {
      ImGui::HBoxLayout loopLayout("##loop_vertical", {ImGui::GetContentRegionAvail().x, -1});
      loopLayout.addStretch(.5);
      ImGui::BeginChild("##loop_vert_child", {-1, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_NavFlattened,
                        ImGuiWindowFlags_NoBackground);
      {
        ImGui::BeginDisabled(!m_loopVertically);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SpinInt("##parallax_y", &m_scrollY, 1, 100, m_loopVertically ? nullptr : "")) {
          m_scrollY = std::clamp(m_scrollY, -32, 32);
        }
        ImGui::EndDisabled();
      }
      ImGui::EndChild();
      loopLayout.addStretch(.5);
    }
  }
  loopVertGroup.end();
}

void Dialog_ChangeParallax::save() {
  m_command->image = m_image;
  m_command->loopVertically = m_loopVertically;
  m_command->loopHorizontally = m_loopHorizontally;
  m_command->scrollX = m_scrollX;
  m_command->scrollY = m_scrollY;
}

void Dialog_ChangeParallax::drawPickers() {
  if (m_imagePicker) {
    if (const auto [closed, confirmed] = m_imagePicker->draw(); closed) {
      if (confirmed) {
        m_imagePicker->accept();
        m_image = m_imagePicker->selectedImage();
      }
    }
  }
}
