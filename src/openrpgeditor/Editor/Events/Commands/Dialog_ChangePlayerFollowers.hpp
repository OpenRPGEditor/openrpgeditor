#pragma once
#include "Database/EventCommands/ChangePlayerFollowers.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangePlayerFollowers : EventCommandDialog<ChangePlayerFollowersCommand> {
  Dialog_ChangePlayerFollowers() = delete;
  explicit Dialog_ChangePlayerFollowers(const std::string& name, const std::shared_ptr<ChangePlayerFollowersCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangePlayerFollowers", 29, 5) {
    m_checkIfOn = static_cast<int>(m_command->followersEnabled);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_checkIfOn;
  std::tuple<bool, bool> result;
};