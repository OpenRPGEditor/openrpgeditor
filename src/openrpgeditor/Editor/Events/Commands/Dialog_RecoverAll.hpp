#pragma once
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/Commands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/RecoverAll.hpp"

struct Dialog_RecoverAll : EventCommandDialog<RecoverAllCommand> {
  Dialog_RecoverAll() = delete;
  explicit Dialog_RecoverAll(const std::string& name, const std::shared_ptr<RecoverAllCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "RecoverAll", 29, 6) {
    m_actorGroup.setup(m_command->comparison, m_command->value);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
};