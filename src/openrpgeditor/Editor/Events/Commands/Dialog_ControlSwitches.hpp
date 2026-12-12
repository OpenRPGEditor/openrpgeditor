#pragma once
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"

struct Dialog_ControlSwitches : EventCommandDialog<ControlSwitches> {
  Dialog_ControlSwitches() = delete;
  explicit Dialog_ControlSwitches(const std::string& name, const std::shared_ptr<ControlSwitches>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ControlSwitches", 30, 8, ImGuiWindowFlags_NoResize) {
    m_start = m_command->start;
    m_end = m_command->end;
    m_operationGroup.setup(static_cast<int>(m_command->turnOff));
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  OperationGroup m_operationGroup{trNOOP("ON"), trNOOP("OFF")};
  int m_start;
  int m_end;
  int m_rangeMin{1};
  int m_rangeMax{1};
  int m_operation{0};

  std::optional<VariableSwitchPicker> picker;
};