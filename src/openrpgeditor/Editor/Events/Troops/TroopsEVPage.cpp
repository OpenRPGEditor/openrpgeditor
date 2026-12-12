#include "Editor/Events/Troops/TroopsEVPage.hpp"

#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "orei18n.hpp"

#include <imgui.h>

#include <algorithm>
#include <format>

namespace {
// The most enemies a troop has, which the enemy condition picks from
constexpr int MaxTroopMembers = 8;
} // namespace

void TroopsEVPage::draw(Troop& troop, const int index) {
  Troop::Page& page = troop.pages()[index];
  // Bound again whenever the page's commands moved
  if (m_boundCommands != &page.list()) {
    m_commandEditor.setCommands(&page.list());
    m_commandEditor.setTroopId(troop.id());
    m_boundCommands = &page.list();
  }

  drawPickers(page);
  drawConditions(troop, page);
  m_commandEditor.draw();
}

void TroopsEVPage::drawPickers(Troop::Page& page) {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        page.conditions().setActorId(m_actorPicker->selection());
      }
      m_actorPicker.reset();
    }
  }
  if (m_switchPicker) {
    if (const auto [closed, confirmed] = m_switchPicker->draw(); closed) {
      if (confirmed) {
        page.conditions().setSwitchId(m_switchPicker->selection());
      }
      m_switchPicker.reset();
    }
  }
}

void TroopsEVPage::drawConditions(const Troop& troop, Troop::Page& page) {
  Troop::Conditions& conditions = page.conditions();
  GroupBox group(trNOOP("Conditions"), "##orpg_troop_page_conditions", {-FLT_MIN, 0});
  if (group.begin() && ImGui::BeginTable("##orpg_troop_page_conditions_table", 2, ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("##condition", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
    // A condition's checkbox, and its settings, which are only editable while it's checked
    const auto condition = [](const char* label, const bool valid, const auto& setValid) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      if (bool checked = valid; ImGui::Checkbox(label, &checked)) {
        setValid(checked);
      }
      ImGui::TableNextColumn();
    };
    const float fieldWidth = ImGui::GetScaledValue(90.f);

    condition(trNOOP("Turn"), conditions.turnValid(), [&](const bool v) { conditions.setTurnValid(v); });
    ImGui::BeginDisabled(!conditions.turnValid());
    ImGui::SetNextItemWidth(fieldWidth);
    if (int value = conditions.turnA(); ImGui::InputInt("##turn_a", &value)) {
      conditions.setTurnA(std::clamp(value, 0, 9999));
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("+");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fieldWidth);
    if (int value = conditions.turnB(); ImGui::InputInt("##turn_b", &value)) {
      conditions.setTurnB(std::clamp(value, 0, 9999));
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("* X");
    ImGui::EndDisabled();

    condition(trNOOP("Enemy HP"), conditions.enemyValid(), [&](const bool v) { conditions.setEnemyValid(v); });
    ImGui::BeginDisabled(!conditions.enemyValid());
    {
      const auto enemyLabel = [&troop](const int i) {
        const auto& members = troop.members();
        return std::format("#{} {}", i + 1, i < static_cast<int>(members.size()) ? Database::instance()->enemyNameOrId(members[i].enemyId()) : "?");
      };
      ImGui::SetNextItemWidth(fieldWidth * 2);
      if (ImGui::BeginCombo("##enemy_index", enemyLabel(conditions.enemyIndex()).c_str())) {
        for (int i = 0; i < MaxTroopMembers; ++i) {
          if (ImGui::Selectable(enemyLabel(i).c_str(), i == conditions.enemyIndex())) {
            conditions.setEnemyIndex(i);
          }
        }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      ImGui::SetNextItemWidth(fieldWidth);
      if (int value = conditions.enemyHp(); ImGui::SliderInt("##enemy_hp", &value, 0, 100, "%d%%")) {
        conditions.setEnemyHp(value);
      }
      ImGui::SameLine();
      ImGui::TextUnformatted(trNOOP("or below"));
    }
    ImGui::EndDisabled();

    condition(trNOOP("Actor HP"), conditions.actorValid(), [&](const bool v) { conditions.setActorValid(v); });
    ImGui::BeginDisabled(!conditions.actorValid());
    if (ImGui::Button(std::format("{}##actor", Database::instance()->actorNameOrId(conditions.actorId())).c_str(), {fieldWidth * 2, 0})) {
      m_actorPicker.emplace(Database::instance()->actors->actorList(), conditions.actorId());
      m_actorPicker->setOpen(true);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fieldWidth);
    if (int value = conditions.actorHp(); ImGui::SliderInt("##actor_hp", &value, 0, 100, "%d%%")) {
      conditions.setActorHp(value);
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(trNOOP("or below"));
    ImGui::EndDisabled();

    condition(trNOOP("Switch"), conditions.switchValid(), [&](const bool v) { conditions.setSwitchValid(v); });
    ImGui::BeginDisabled(!conditions.switchValid());
    if (ImGui::Button(std::format("{}##switch", Database::instance()->switchNameOrId(conditions.switchId())).c_str(), {fieldWidth * 2, 0})) {
      m_switchPicker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), conditions.switchId());
      m_switchPicker->setOpen(true);
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(trNOOP("is ON"));
    ImGui::EndDisabled();

    condition(trNOOP("Turn End"), conditions.turnEnding(), [&](const bool v) { conditions.setTurnEnding(v); });

    // How often the page runs once its conditions are met
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(trNOOP("Span"));
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(fieldWidth * 2);
    if (int value = page.span(); ImGui::EnumCombo<Span>("##span", value, DecodeEnumName(static_cast<Span>(page.span())).c_str())) {
      page.setSpan(value);
    }
    ImGui::EndTable();
  }
  group.end();
}
