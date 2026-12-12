#pragma once
#include "Database/Actor.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

#include "Database/EventCommands/ChangeNickname.hpp"

struct Dialog_ChangeNickname : EventCommandDialog<ChangeNicknameCommand> {
  Dialog_ChangeNickname() = delete;
  explicit Dialog_ChangeNickname(const std::string& name, const std::shared_ptr<ChangeNicknameCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeNickname", 29, 7) {
    m_actorBox.setup(m_command->actor);
    m_actorNickname = m_command->nick;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  GameObjectBox<ActorPicker> m_actorBox;
  std::string m_actorNickname;
};