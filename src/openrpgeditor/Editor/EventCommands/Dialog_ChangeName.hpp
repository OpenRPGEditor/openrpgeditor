#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeName.hpp"

struct Dialog_ChangeName : EventCommandDialog<ChangeNameCommand> {
  Dialog_ChangeName() = delete;
  explicit Dialog_ChangeName(const std::string& name, const std::shared_ptr<ChangeNameCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeName", 29, 7) {
    m_actor = m_command->actor;
    m_actorName = m_command->name;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_actor;
  std::string m_actorName;

  std::optional<ActorPicker> m_actorPicker;
};