#include "Editor/EventCommands/Dialog_ChangeEnemyMP.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>
void Dialog_ChangeEnemyMP::drawContents() {
  GroupBox enemyGroupBox(trNOOP("Enemy"), "##change_enemy_mp_enemy_group", {-1, 0});
  if (enemyGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);

    auto preview = Database::instance()->troopMemberName(m_troopId, m_troopMemberSelection);
    if (m_troopMemberSelection >= 0) {
      preview = std::format("#{} {}", m_troopMemberSelection + 1, preview);
    }

    if (ImGui::BeginCombo("##enemy_recover_all_change_list", preview.c_str())) {
      for (int i = -1; i < 8; ++i) {
        auto name = Database::instance()->troopMemberName(m_troopId, i);
        if (i >= 0) {
          name = std::format("#{} {}", i + 1, name);
        }

        if (ImGui::Selectable(name.c_str(), i == m_troopMemberSelection)) {
          m_troopMemberSelection = i;
        }
      }
      ImGui::EndCombo();
    }
  }
  enemyGroupBox.end();

  m_operationGroup.draw();
  m_operandGroup.draw();
}

void Dialog_ChangeEnemyMP::save() {
  m_command->troopMember = m_troopMemberSelection;
  m_command->troopMemberOp = static_cast<QuantityChangeOp>(m_operationGroup.operation());
  m_command->quantitySource = static_cast<QuantityChangeSource>(m_operandGroup.type());

  m_command->quantity = m_operandGroup.value();
}
