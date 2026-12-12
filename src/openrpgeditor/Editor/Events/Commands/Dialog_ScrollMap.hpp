#pragma once
#include "Database/EventCommands/ScrollMap.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ScrollMap : EventCommandDialog<ScrollMapCommand> {
  Dialog_ScrollMap() = delete;
  explicit Dialog_ScrollMap(const std::string& name, const std::shared_ptr<ScrollMapCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ScrollMap", 60, 5, ImGuiWindowFlags_NoResize) {
    m_direction = static_cast<int>(m_command->direction);
    m_distance = m_command->distance;
    m_speed = static_cast<int>(m_command->speed);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_direction;
  int m_distance;
  int m_speed;
};