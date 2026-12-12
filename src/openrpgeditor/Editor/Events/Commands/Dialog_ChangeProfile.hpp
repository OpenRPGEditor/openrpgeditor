#pragma once
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeProfile.hpp"

struct Dialog_ChangeProfile : EventCommandDialog<ChangeProfileCommand> {
  Dialog_ChangeProfile() = delete;
  explicit Dialog_ChangeProfile(const std::string& name, const std::shared_ptr<ChangeProfileCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeProfile", 60, 7) {
    m_actorBox.setup(m_command->actor);
    m_profile = m_command->profile;
  }

protected:
  void drawContents() override;
  void save() override;

private:
  friend int multilineTextCallback(ImGuiInputTextCallbackData* data);

  static int multilineTextCallback(ImGuiInputTextCallbackData* data);

  GameObjectBox<ActorPicker> m_actorBox;
  std::string m_profile;
};