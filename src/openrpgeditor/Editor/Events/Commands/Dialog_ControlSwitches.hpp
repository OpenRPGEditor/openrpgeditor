#pragma once
#include "Database/EventCommands/ControlSwitches.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/OperationGroup.hpp"
#include "Editor/Events/Commands/Groups/RangeGroup.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

struct Dialog_ControlSwitches : EventCommandDialog<ControlSwitches> {
  Dialog_ControlSwitches() = delete;
  explicit Dialog_ControlSwitches(const std::string& name, const std::shared_ptr<ControlSwitches>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ControlSwitches", 30, 8, ImGuiWindowFlags_NoResize) {
    m_rangeGroup.setup(m_command->start, m_command->end);
    m_operationGroup.setup(static_cast<int>(m_command->turnOff));
  }

protected:
  void drawPickers() override { m_rangeGroup.drawPicker(); }
  void drawContents() override;
  void save() override;

private:
  RangeGroup m_rangeGroup{trNOOP("Switch"), VariableSwitchPicker::Type::Switch};
  OperationGroup m_operationGroup{trNOOP("ON"), trNOOP("OFF")};
};