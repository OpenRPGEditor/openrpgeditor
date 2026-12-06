#pragma once
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/LocationGroup.hpp"

struct Dialog_SetVehicleLocation : EventCommandDialog<SetVehicleLocationCommand> {
  Dialog_SetVehicleLocation() = delete;
  explicit Dialog_SetVehicleLocation(const std::string& name, const std::shared_ptr<SetVehicleLocationCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SetVehicleLocation", 40, 16, ImGuiWindowFlags_NoResize) {
    m_locationGroup.setup(static_cast<int>(m_command->mode), m_command->mapId, m_command->x, m_command->y);
    m_vehicle = static_cast<int>(m_command->vehicle);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  LocationGroup m_locationGroup{true, false};
  int m_vehicle{};
};