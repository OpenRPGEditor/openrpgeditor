#include "Editor/Events/Commands/Dialog_ChangeVehicleImage.hpp"

#include "Database/Database.hpp"
#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

namespace {
const Vehicle& vehicleOf(const VehicleType type) {
  switch (type) {
  case VehicleType::Ship:
    return Database::instance()->system->ship();
  case VehicleType::Airship:
    return Database::instance()->system->airship();
  case VehicleType::Boat:
  default:
    return Database::instance()->system->boat();
  }
}
} // namespace

Dialog_ChangeVehicleImage::Dialog_ChangeVehicleImage(const std::string& name, const std::shared_ptr<ChangeVehicleImageCommand>& cmd)
: EventCommandDialog(name, cmd, "ChangeVehicleImage", 40, 6) {
  if (!cmd) {
    // A new command starts with the vehicle's image from the database
    const Vehicle& vehicle = vehicleOf(m_command->vehicle);
    m_command->picture = vehicle.characterName();
    m_command->pictureIndex = vehicle.characterIndex();
  }
  m_vehicle = m_command->vehicle;
  m_image.set(m_command->picture, m_command->pictureIndex);
}

void Dialog_ChangeVehicleImage::drawContents() {
  GroupBox vehicleGroup(trNOOP("Vehicle"), "##change_vehicle_image_vehicle_group", {-1, 0});
  if (vehicleGroup.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::EnumCombo("##change_vehicle_image_vehicle_selection", m_vehicle)) {
      // Another vehicle starts with its own image
      const Vehicle& vehicle = vehicleOf(m_vehicle);
      m_image.set(vehicle.characterName(), vehicle.characterIndex());
    }
  }
  vehicleGroup.end();

  GroupBox imageGroup(trNOOP("Image"), "##change_vehicle_image_image_group", {-1, 0});
  if (imageGroup.begin()) {
    ImGui::HBoxLayout imageLayout("##change_vehicle_image_image_layout", {ImGui::GetContentRegionAvail().x, 0}, 0);
    imageLayout.addStretch(0.5f);
    m_image.draw("##char_image", ImGui::GetDPIScaledSize(FaceSheet::faceWidth(), FaceSheet::faceHeight()));
    imageLayout.addStretch(0.5f);
  }
  imageGroup.end();
}

void Dialog_ChangeVehicleImage::save() {
  m_command->vehicle = m_vehicle;
  m_command->picture = m_image.sheet();
  m_command->pictureIndex = m_image.index();
}
