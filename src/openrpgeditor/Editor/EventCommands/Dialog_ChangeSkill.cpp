#include "Editor/EventCommands/Dialog_ChangeSkill.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeSkill::drawContents() {
  m_actorGroup.draw();
  m_operationGroup.draw();
  GroupBox skillGroupBox(trNOOP("Skill"), "##change_skill_skill_group", {-1, 0});
  if (skillGroupBox.begin()) {
    ImGui::PushID("##change_skill_skill_selection");
    if (ImGui::EllipsesButton((std::format("{:04} ", m_skill) + Database::instance()->skillNameOrId(m_skill)).c_str(), ImVec2{-1, 0})) {
      m_skillPicker = SkillPicker(Database::instance()->skills->skills(), m_skill);
      m_skillPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  skillGroupBox.end();
  layout().addStretch();
}

void Dialog_ChangeSkill::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->skill = m_skill;
  m_command->skillOp = static_cast<SkillOperation>(m_operationGroup.operation());
  m_command->value = m_actorGroup.value();
}

void Dialog_ChangeSkill::drawPickers() {
  if (m_skillPicker) {
    if (const auto [closed, confirmed] = m_skillPicker->draw(); closed) {
      if (confirmed) {
        m_skill = m_skillPicker->selection();
      }
      m_skillPicker.reset();
    }
  }
}