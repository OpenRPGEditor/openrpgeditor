#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/Class.hpp"
#include "Database/EventCommands/ChangeClass.hpp"

struct Dialog_ChangeClass : EventCommandDialog<ChangeClassCommand> {
  Dialog_ChangeClass() = delete;
  explicit Dialog_ChangeClass(const std::string& name, const std::shared_ptr<ChangeClassCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeClass", 29, 7) {
    m_actor = m_command->actor;
    m_class = m_command->classId;
    m_saveLevel = m_command->saveLevel;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  int m_actor;
  int m_class;
  bool m_saveLevel;

  std::optional<ActorPicker> m_actorPicker;
  std::optional<ClassPicker> m_classPicker;
};