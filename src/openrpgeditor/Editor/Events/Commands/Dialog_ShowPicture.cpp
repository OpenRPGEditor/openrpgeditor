#include "Editor/Events/Commands/Dialog_ShowPicture.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <tuple>

void Dialog_ShowPicture::drawContents() {

  GroupBox pictureGroup(trNOOP("Picture"), "##show_picture_image_group", {-1, 0});
  if (pictureGroup.begin()) {
    GroupBox numberGroupBox(trNOOP("Number"), "##show_picture_number", {ImGui::GetContentRegionAvail().x * 0.25f, 0});
    if (numberGroupBox.begin()) {
      ImGui::SetNextItemWidth(-1.f);
      if (ImGui::SpinInt("##show_picture_number_input", &m_number, 1, 100)) {
        m_number = std::clamp(m_number, 1, 999);
      }
    }
    numberGroupBox.end();
    ImGui::SameLine();
    GroupBox imageGroupBox(trNOOP("Image"), "##show_picture_image", {-1, 0});
    if (imageGroupBox.begin()) {
      if (ImGui::EllipsesButton(std::format("{}##show_picture_image_button", Database::imageText(m_imageName)).c_str(), {-1, 0})) {
        m_imagePicker->setImageInfo(m_imageName);
        m_imagePicker->setOpen(true);
      }
    }
    imageGroupBox.end();
  }
  pictureGroup.end();
  {
    ImGui::HBoxLayout innerLayout("##show_picture_inner_layout", {-1, 0}, 0);
    m_positionGroup.draw(ImGui::GetContentRegionAvail().x * .75f);
    {
      ImGui::VBoxLayout innerInnerLayout("##show_picture_inner_inner", {-1, 0});
      m_zoomGroup.draw();
      m_blendGroup.draw();
    }
  }
}

void Dialog_ShowPicture::save() {
  m_command->number = m_number;
  m_command->imageName = m_imageName;
  m_command->origin = static_cast<PictureOrigin>(m_positionGroup.origin());
  m_command->type = static_cast<PictureDesignationSource>(m_positionGroup.type());
  m_command->value1 = m_positionGroup.x();
  m_command->value2 = m_positionGroup.y();
  m_command->zoomX = m_zoomGroup.width();
  m_command->zoomY = m_zoomGroup.height();
  m_command->opacityValue = m_blendGroup.opacity();
  m_command->blendMode = static_cast<Blend>(m_blendGroup.blendMode());
}

void Dialog_ShowPicture::drawPickers() {
  if (const auto [closed, confirmed] = m_imagePicker->draw(); closed) {
    if (confirmed) {
      m_imagePicker->accept();
      m_imageName = m_imagePicker->selectedImage();
    }
  }
}