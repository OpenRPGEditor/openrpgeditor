#pragma once
#include "Editor/CommonUI/GameObjectBox.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"
#include "Editor/EventCommands/Groups/OperationGroup.hpp"
#include "Editor/EventCommands/Groups/TargetActorGroup.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeSkill.hpp"
#include "Database/Skill.hpp"

struct Dialog_ChangeSkill : EventCommandDialog<ChangeSkillCommand> {
  Dialog_ChangeSkill() = delete;
  explicit Dialog_ChangeSkill(const std::string& name, const std::shared_ptr<ChangeSkillCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeSkill", 29, 10) {
    m_actorGroup.setup(m_command->comparison, m_command->value);
    m_operationGroup.setup(static_cast<int>(m_command->skillOp));
    m_skillBox.setup(m_command->skill);
  }

protected:
  void drawContents() override;
  void save() override;

private:
  TargetActorGroup m_actorGroup;
  OperationGroup m_operationGroup{trNOOP("Forget"), trNOOP("Learn")};
  GameObjectBox<SkillPicker> m_skillBox;
};