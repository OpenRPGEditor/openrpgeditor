#pragma once
#include "Editor/CommonUI/GameObjectBox.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/NameInput.hpp"

struct Dialog_NameInputProcessing : EventCommandDialog<NameInputCommand> {
  Dialog_NameInputProcessing() = delete;
  explicit Dialog_NameInputProcessing(const std::string& name, const std::shared_ptr<NameInputCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "NameInputProcessing", 30, 7) {
    m_actorBox.setup(m_command->actorId);
    m_maxChar = m_command->maxChar;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  GameObjectBox<ActorPicker> m_actorBox;
  int m_maxChar;

  std::tuple<bool, bool> m_result;
};