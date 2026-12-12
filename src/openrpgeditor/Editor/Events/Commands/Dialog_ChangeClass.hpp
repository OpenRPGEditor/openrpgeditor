#pragma once
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeClass.hpp"

struct Dialog_ChangeClass : EventCommandDialog<ChangeClassCommand> {
  Dialog_ChangeClass() = delete;
  explicit Dialog_ChangeClass(const std::string& name, const std::shared_ptr<ChangeClassCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeClass", 29, 7) {
    m_actorBox.setup(m_command->actor);
    m_classBox.setup(m_command->classId);
    m_saveLevel = m_command->saveLevel;
  }

protected:
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  GameObjectBox<ActorPicker> m_actorBox;
  GameObjectBox<ClassPicker> m_classBox;
  bool m_saveLevel;
};