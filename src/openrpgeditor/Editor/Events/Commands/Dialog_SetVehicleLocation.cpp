#include "Editor/Events/Commands/Dialog_SetVehicleLocation.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_SetVehicleLocation::drawContents() {
  GroupBox vehicleGroupBox(trNOOP("Vehicle"), "##set_vehicle_location_vehicle_group", {-1, 0});
  if (vehicleGroupBox.begin()) {
    ImGui::PushItemWidth(-1);
    if (ImGui::BeginCombo("##set_vehicle_location_vehicle_selection", DecodeEnumName(magic_enum::enum_cast<VehicleType>(m_vehicle).value_or(VehicleType::Boat)).c_str())) {
      for (auto& vehicle : magic_enum::enum_values<VehicleType>()) {
        bool selected = m_vehicle == static_cast<int>(vehicle);
        if (ImGui::Selectable(DecodeEnumName(vehicle).c_str(), selected)) {
          m_vehicle = static_cast<int>(vehicle);
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
  }
  vehicleGroupBox.end();
  m_locationGroup.draw();
}

void Dialog_SetVehicleLocation::save() {
  m_command->vehicle = static_cast<VehicleType>(m_vehicle);
  m_command->mode = static_cast<TransferMode>(m_locationGroup.type());
  m_command->mapId = m_locationGroup.mapId();
  m_command->x = m_locationGroup.x();
  m_command->y = m_locationGroup.y();
}
