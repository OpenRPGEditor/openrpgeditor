#pragma once
#include "Database/EventCommands/SetEventLocation.hpp"
#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_SetEventLocation : EventCommandDialog<SetEventLocationCommand> {
  Dialog_SetEventLocation() = delete;
  explicit Dialog_SetEventLocation(const std::string& name, const std::shared_ptr<SetEventLocationCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SetEventLocation", 40, 18, ImGuiWindowFlags_NoResize) {
    m_mode = static_cast<int>(m_command->mode);
    m_event = m_command->event;

    if (m_command->mode == TransferMode::Variable_Designation) {
      m_xVar = m_command->x;
      m_yVar = m_command->y;
    } else if (m_command->mode == TransferMode::Exchange_With_Another_Event) {
      m_otherEvent = m_command->x;
      m_yVar = 0;
    } else {
      m_x = m_command->x;
      m_y = m_command->y;
    }
    m_direction = static_cast<int>(m_command->direction);
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  // If exchanging, it uses x_var for event id
  int m_event{};
  int m_mode{};
  int m_x{};
  int m_y{};
  int m_direction{};

  int m_xVar{1};
  int m_yVar{1};
  int m_otherEvent{0};
  int m_variableSelection{};

  std::optional<VariableSwitchPicker> m_variablePicker;
  std::optional<EventTilePicker> m_eventTilePicker;
};