#include "Editor/Events/Commands/Dialog_RotatePicture.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_RotatePicture::drawContents() {
  GroupBox pictureGroup(trNOOP("Picture Number"), "##rotate_picture_picture_number_group", {-1, 0});
  if (pictureGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##rotate_picture_picture_number", &m_picture)) {
      m_picture = std::clamp(m_picture, 1, 999);
    }
  }
  pictureGroup.end();
  GroupBox rotationGroup(trNOOP("Rotation"), "##rotate_picture_rotation_group", {-1, 0});
  if (rotationGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##rotate_picture_rotation", &m_rotation)) {
      m_rotation = std::clamp(m_rotation, 0, 90);
    }
  }
  rotationGroup.end();
}

void Dialog_RotatePicture::save() {
  m_command->picture = m_picture;
  m_command->rotation = m_rotation;
}
