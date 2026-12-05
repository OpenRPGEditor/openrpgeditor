#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/NameInput.hpp"

struct Dialog_NameInputProcessing : EventCommandDialog<NameInputCommand> {
  Dialog_NameInputProcessing() = delete;
  explicit Dialog_NameInputProcessing(const std::string& name, const std::shared_ptr<NameInputCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "NameInputProcessing", 30, 7) {
    m_actor = m_command->actorId;
    m_maxChar = m_command->maxChar;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_actor;
  int m_maxChar;

  std::optional<ActorPicker> m_actorPicker;
  std::tuple<bool, bool> m_result;
};