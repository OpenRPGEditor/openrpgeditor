#include "Editor/Events/Commands/Dialog_ErasePicture.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ErasePicture::drawContents() {
  GroupBox pictureGroup(trNOOP("Picture Number"), "##erase_picture_picture_number_group", {-1, 0});
  if (pictureGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##erase_picture_picture_number", &m_picture)) {
      m_picture = std::clamp(m_picture, 1, 999);
    }
  }
  pictureGroup.end();
}

void Dialog_ErasePicture::save() { m_command->picture = m_picture; }
