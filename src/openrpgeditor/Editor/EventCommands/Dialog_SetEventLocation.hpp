#pragma once
#include "Database/EventCommands/SetEventLocation.hpp"
#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/LocationGroup.hpp"

struct Dialog_SetEventLocation : EventCommandDialog<SetEventLocationCommand> {
  Dialog_SetEventLocation() = delete;
  explicit Dialog_SetEventLocation(const std::string& name, const std::shared_ptr<SetEventLocationCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SetEventLocation", 40, 18, ImGuiWindowFlags_NoResize) {
    m_locationGroup.setup(static_cast<int>(m_command->mode), 0, m_command->x, m_command->y);
    m_event = m_command->event;
    m_direction = static_cast<int>(m_command->direction);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  LocationGroup m_locationGroup{false, true};
  int m_event{};
  int m_direction{};
};