#include "Editor/Events/Commands/Dialog_MovePicture.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_MovePicture::drawContents() {
  GroupBox pictureGroupBox(trNOOP("Picture Number"), "##move_picture_picture_group", {-1, 0});
  if (pictureGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SpinInt("##move_picture_picture_id", &m_number)) {
      m_number = std::clamp(m_number, 1, 999);
    }
  }
  pictureGroupBox.end();
  {
    ImGui::HBoxLayout pictureInnerLayout("##move_picture_inner", {-1, 0});
    m_positionGroup.draw(ImGui::GetContentRegionAvail().x * .75f);
    {
      ImGui::VBoxLayout innerInnerLayout("##move_picture_inner_inner", {-1, 0});
      m_zoomGroup.draw();
      m_blendGroup.draw();
    }
  }
  m_durationGroup.draw();
}

void Dialog_MovePicture::save() {
  m_command->picture = m_number;
  m_command->origin = static_cast<PictureOrigin>(m_positionGroup.origin());
  m_command->pictureLocation = static_cast<PictureDesignationSource>(m_positionGroup.type());
  m_command->x = m_positionGroup.x();
  m_command->y = m_positionGroup.y();
  m_command->width = m_zoomGroup.width();
  m_command->height = m_zoomGroup.height();
  m_command->opacity = m_blendGroup.opacity();
  m_command->blendMode = static_cast<Blend>(m_blendGroup.blendMode());
  m_command->duration = m_durationGroup.duration();
  m_command->waitForCompletion = m_durationGroup.waitForCompletion();
}
