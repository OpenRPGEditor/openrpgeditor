#include "Editor/Events/Commands/Dialog_ChangeSkill.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeSkill::drawContents() {
  m_actorGroup.draw();
  m_operationGroup.draw();
  GroupBox skillGroupBox(trNOOP("Skill"), "##change_skill_skill_group", {-1, 0});
  if (skillGroupBox.begin()) {
    m_skillBox.draw();
  }
  skillGroupBox.end();
  layout().addStretch();
}

void Dialog_ChangeSkill::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->skill = m_skillBox.id();
  m_command->skillOp = static_cast<SkillOperation>(m_operationGroup.operation());
  m_command->value = m_actorGroup.value();
}
