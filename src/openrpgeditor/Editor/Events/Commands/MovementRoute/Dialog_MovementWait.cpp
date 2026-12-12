#include "Editor/Events/Commands/MovementRoute/Dialog_MovementWait.hpp"

void Dialog_MovementWait::drawContents() { m_durationGroup.draw(); }

void Dialog_MovementWait::save() { m_command->duration = m_durationGroup.duration(); }
