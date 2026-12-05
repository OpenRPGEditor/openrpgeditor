#pragma once
#include "Database/Actor.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/EventCommands/ChangeNickname.hpp"

struct Dialog_ChangeNickname : EventCommandDialog<ChangeNicknameCommand> {
  Dialog_ChangeNickname() = delete;
  explicit Dialog_ChangeNickname(const std::string& name, const std::shared_ptr<ChangeNicknameCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeNickname", 29, 7) {
    m_actor = m_command->actor;
    m_actorNickname = m_command->nick;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_actor = 1;
  std::string m_actorNickname;

  std::optional<ActorPicker> m_actorPicker;
};