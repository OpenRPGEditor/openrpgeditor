#pragma once
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

#include "Database/Actor.hpp"
#include "Database/EventCommands/ChangeSkill.hpp"
#include "Database/Skill.hpp"

struct Dialog_ChangeSkill : EventCommandDialog<ChangeSkillCommand> {
  Dialog_ChangeSkill() = delete;
  explicit Dialog_ChangeSkill(const std::string& name, const std::shared_ptr<ChangeSkillCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeSkill", 29, 10) {
    m_comparison = static_cast<int>(m_command->comparison);
    if (m_command->comparison == ActorComparisonSource::Variable)
      m_var = m_command->value;
    else
      m_actor = m_command->value;
    m_skillOp = static_cast<int>(m_command->skillOp);
    m_skill = m_command->skill;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_comparison;
  int m_actor{1};
  int m_skillOp;
  int m_skill{1};

  int m_var{1};

  std::optional<ActorPicker> m_actorPicker;
  std::optional<SkillPicker> m_skillPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};