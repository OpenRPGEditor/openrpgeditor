#pragma once
#include "Editor/CommonUI/GameObjectBox.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeName.hpp"

struct Dialog_ChangeName : EventCommandDialog<ChangeNameCommand> {
  Dialog_ChangeName() = delete;
  explicit Dialog_ChangeName(const std::string& name, const std::shared_ptr<ChangeNameCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeName", 29, 7) {
    m_actorBox.setup(m_command->actor);
    m_actorName = m_command->name;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  GameObjectBox<ActorPicker> m_actorBox;
  std::string m_actorName;
};