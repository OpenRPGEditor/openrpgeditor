#include "Editor/Events/Commands/Dialog_ControlSwitches.hpp"

void Dialog_ControlSwitches::drawContents() {
  m_rangeGroup.draw();
  m_operationGroup.draw();
}

void Dialog_ControlSwitches::save() {
  m_command->start = m_rangeGroup.start();
  m_command->end = m_rangeGroup.end();
  m_command->turnOff = static_cast<ValueControl>(m_operationGroup.operation());
}
