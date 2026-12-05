#pragma once
#include "Database/EventCommands/SetVehicleLocation.hpp"
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_SetVehicleLocation : EventCommandDialog<SetVehicleLocationCommand> {
  Dialog_SetVehicleLocation() = delete;
  explicit Dialog_SetVehicleLocation(const std::string& name, const std::shared_ptr<SetVehicleLocationCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SetVehicleLocation", 40, 16, ImGuiWindowFlags_NoResize) {
    m_mode = static_cast<int>(m_command->mode);
    m_vehicle = static_cast<int>(m_command->vehicle);
    if (m_command->mode == TransferMode::Variable_Designation) {
      m_mapIdVar = m_command->mapId;
      m_xVar = m_command->x;
      m_yVar = m_command->y;
    } else {
      m_mapId = m_command->mapId;
      m_x = m_command->x;
      m_y = m_command->y;
    }
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_vehicle{};
  int m_mode{};
  int m_mapId{};
  int m_x{};
  int m_y{};

  int m_mapIdVar{1};
  int m_xVar{1};
  int m_yVar{1};
  int m_variableSelection{};

  std::optional<VariableSwitchPicker> m_variablePicker;
  std::optional<EventTilePicker> m_eventTilePicker;
};