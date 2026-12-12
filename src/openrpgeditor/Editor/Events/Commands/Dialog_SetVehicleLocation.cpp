#include "Editor/Events/Commands/Dialog_SetVehicleLocation.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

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
    ImGui::EnumCombo<VehicleType>("##set_vehicle_location_vehicle_selection", m_vehicle);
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
