#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeImage.hpp"

#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

void Dialog_MovementChangeImage::drawContents() {
  GroupBox imageGroup(trNOOP("Image"), "##movement_change_image_image_group", {-1, 0});
  if (imageGroup.begin()) {
    ImGui::HBoxLayout imageLayout("##movement_change_image_image_layout", {ImGui::GetContentRegionAvail().x, 0}, 0);
    imageLayout.addStretch(0.5f);
    m_image.draw("##event_image", ImGui::GetDPIScaledSize(FaceSheet::faceWidth(), FaceSheet::faceHeight()));
    imageLayout.addStretch(0.5f);
  }
  imageGroup.end();
}
