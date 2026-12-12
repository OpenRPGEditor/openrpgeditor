#pragma once
#include "Database/EventCommands/ScrollingText.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ShowScrollingText : EventCommandDialog<ShowScrollTextCommand> {
  explicit Dialog_ShowScrollingText(const std::string& name, const std::shared_ptr<ShowScrollTextCommand>& command = nullptr)
  : EventCommandDialog(name, command, "ShowScrollingText", 64, 12) {
    m_speed = m_command->speed;
    m_noFast = m_command->noFast;
    for (const auto& line : m_command->text) {
      m_text += (m_text.empty() ? "" : "\n") + line->text;
    }
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_speed;
  bool m_noFast;
  std::string m_text;
};
