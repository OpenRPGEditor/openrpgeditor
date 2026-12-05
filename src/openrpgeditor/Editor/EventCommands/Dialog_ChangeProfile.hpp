#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeProfile.hpp"

struct Dialog_ChangeProfile : EventCommandDialog<ChangeProfileCommand> {
  Dialog_ChangeProfile() = delete;
  explicit Dialog_ChangeProfile(const std::string& name, const std::shared_ptr<ChangeProfileCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeProfile", 60, 7) {
    m_actor = m_command->actor;
    m_profile = m_command->profile;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  friend int multilineTextCallback(ImGuiInputTextCallbackData* data);

  static int multilineTextCallback(ImGuiInputTextCallbackData* data);

  int m_actor;
  std::string m_profile;

  std::optional<ActorPicker> m_actorPicker;
};