#pragma once
#include "Database/EventCommands/ShowBalloonIcon.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ShowBalloonIcon : EventCommandDialog<ShowBalloonIconCommand> {
  Dialog_ShowBalloonIcon() = delete;
  explicit Dialog_ShowBalloonIcon(const std::string& name, const std::shared_ptr<ShowBalloonIconCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShowBalloonIcon", 36, 7) {
    m_character = m_command->id;
    m_balloonIndex = static_cast<int>(m_command->index);
    m_waitCompletion = m_command->waitForCompletion;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_character;
  int m_balloonIndex;
  bool m_waitCompletion;
};