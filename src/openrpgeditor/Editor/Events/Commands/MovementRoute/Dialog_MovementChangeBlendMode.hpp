#pragma once
#include "Database/EventCommands/MovementRoute/BlendMode.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_MovementChangeBlendMode : EventCommandDialog<MovementChangeBlendModeCommand> {
  explicit Dialog_MovementChangeBlendMode(const std::string& name, const std::shared_ptr<MovementChangeBlendModeCommand>& command = nullptr)
  : EventCommandDialog(name, command, "MovementChangeBlendMode", 20, 4) {
    m_blendMode = m_command->mode;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  Blend m_blendMode;
};
