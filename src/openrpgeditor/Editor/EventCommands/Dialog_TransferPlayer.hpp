#pragma once
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_TransferPlayer : EventCommandDialog<TransferPlayerCommand> {
  Dialog_TransferPlayer() = delete;
  explicit Dialog_TransferPlayer(const std::string& name, const std::shared_ptr<TransferPlayerCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "TransferPlayer", 40, 16, ImGuiWindowFlags_NoResize) {
    m_mode = static_cast<int>(m_command->mode);

    if (m_command->mode == TransferMode::Variable_Designation) {
      m_mapIdVar = m_command->mapId;
      m_xVar = m_command->x;
      m_yVar = m_command->y;
    } else {
      m_mapId = m_command->mapId;
      m_x = m_command->x;
      m_y = m_command->y;
    }
    m_direction = static_cast<int>(m_command->direction);
    m_fade = static_cast<int>(m_command->fade);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_mode;
  int m_mapId;
  int m_x;
  int m_y;
  int m_direction;
  int m_fade;

  int m_mapIdVar{1};
  int m_xVar{1};
  int m_yVar{1};
  int m_varSelection;

  std::optional<VariableSwitchPicker> m_variablePicker;
  std::optional<EventTilePicker> m_eventTilePicker;
};