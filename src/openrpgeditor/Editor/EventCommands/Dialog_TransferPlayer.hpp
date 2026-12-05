#pragma once
#include "Database/EventCommands/TransferPlayer.hpp"
#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/LocationGroup.hpp"

struct Dialog_TransferPlayer : EventCommandDialog<TransferPlayerCommand> {
  Dialog_TransferPlayer() = delete;
  explicit Dialog_TransferPlayer(const std::string& name, const std::shared_ptr<TransferPlayerCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "TransferPlayer", 40, 16, ImGuiWindowFlags_NoResize) {
    m_locationGroup.setup(static_cast<int>(m_command->mode), m_command->mapId, m_command->x, m_command->y);

    m_direction = static_cast<int>(m_command->direction);
    m_fade = static_cast<int>(m_command->fade);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  LocationGroup m_locationGroup{true, false};
  int m_direction;
  int m_fade;
};