#include "Editor/Database/ActionsEditor.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "orei18n.hpp"

#include "Database/Database.hpp"

#include <algorithm>
#include <format>

#include "imgui.h"

void ActionsEditor::draw(const ImVec2& size) {
  if (m_actions == nullptr) {
    return;
  }

  // The dialog comes first, like the pickers in the event command dialogs
  drawPopup();

  GroupBox group(trNOOP("Action Patterns"), "##ActionsEditor_group", size);
  if (group.begin()) {
    if (ImGui::BeginTable("##orpg_actions_editor", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY,
                          ImVec2{ImGui::GetContentRegionMax().x - 15, ImGui::GetContentRegionMax().y - 600})) {
      ImGui::TableSetupColumn("Skill");
      ImGui::TableSetupColumn("Condition");
      ImGui::TableSetupColumn("Rating");
      ImGui::TableHeadersRow();

      for (auto& action : *m_actions) {
        ImGui::PushID(&action);
        ImGui::TableNextRow();
        if (ImGui::TableNextColumn()) {
          if (ImGui::Selectable(std::format("{}##action_{}", Database::instance()->skillNameOrId(action.skillId()), reinterpret_cast<uintptr_t>(&action)).c_str(), m_selectedAction == &action,
                                ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
            m_selectedAction = &action;
            if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
              m_isNewEntry = false;
              m_updateTab = true;
              m_tempEffectAssigned = false;
              m_dialogOpen = true;
            }
          }
          if (ImGui::IsKeyPressed(ImGuiKey_Delete) && m_selectedAction == &action && m_deletingAction == nullptr) {
            m_deletingAction = &action;
            m_selectedAction = nullptr;
          }
        }
        if (ImGui::TableNextColumn()) {
          switch (action.conditionType()) {
          case ActionCondition::Always: {
            ImGui::Text("Always");
            break;
          }
          case ActionCondition::Turn: {
            ImGui::Text("Turn %i + %i * X", static_cast<int>(action.conditionParam1()), static_cast<int>(action.conditionParam2()));
            break;
          }
          case ActionCondition::HP: {
            ImGui::Text("HP %i%% ~ %i%%", static_cast<int>(action.conditionParam1() * 100), static_cast<int>(action.conditionParam2() * 100));
            break;
          }
          case ActionCondition::MP: {
            ImGui::Text("MP %i%% ~ %i%%", static_cast<int>(action.conditionParam1() * 100), static_cast<int>(action.conditionParam2() * 100));
            break;
          }
          case ActionCondition::State: {
            ImGui::Text("State %s", Database::instance()->stateNameOrId(static_cast<int>(action.conditionParam1())).c_str());
            break;
          }
          case ActionCondition::Party_Level: {
            ImGui::Text("Party Level >= %i", static_cast<int>(action.conditionParam1()));
            break;
          }
          case ActionCondition::Switch: {
            ImGui::Text("%s", Database::instance()->switchNameOrId(static_cast<int>(action.conditionParam1())).c_str());
            break;
          }
          default:
            // ImGui::Text("%i %g", effect.dataId, effect.value1);
            break;
          }
        }
        if (ImGui::TableNextColumn()) {
          ImGui::Text("%i", action.rating());
        }

        ImGui::PopID();
      }

      /* Dummy entry for adding new actions */
      ImGui::TableNextRow();
      if (ImGui::TableNextColumn()) {
        if (ImGui::Selectable("##actions_editor_action_dummy", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
          if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
            // m_tempAction = Action();
            m_isNewEntry = true;
            m_updateTab = true;
            m_tempEffectAssigned = false;
            m_selectedAction = &m_tempAction;
            m_dialogOpen = true;
          }
        }
      }
      ImGui::EndTable();
    }
  }
  group.end();

  if (m_deletingAction) {
    std::erase_if(*m_actions, [&](const auto& trait) { return &trait == m_deletingAction; });
    m_deletingAction = nullptr;
  }
}

void ActionsEditor::drawPopup() {
  if (m_selectedAction == nullptr || m_actions == nullptr) {
    return;
  }
  const bool wasOpen = m_dialogOpen;
  if (m_dialog.begin(trNOOP("Action Pattern"), m_dialogOpen)) {
    // Pickers come before the contents so what they pick shows up in the same frame
    if (m_skillPicker) {
      if (auto [closed, confirmed] = m_skillPicker->draw(); closed) {
        if (confirmed) {
          m_selectedAction->setSkillId(m_skillPicker->selection());
        }
        m_skillPicker.reset();
      }
    }
    if (m_statePicker) {
      if (auto [closed, confirmed] = m_statePicker->draw(); closed) {
        if (confirmed) {
          m_selectedAction->setConditionParam1(static_cast<float>(m_statePicker->selection()));
        }
        m_statePicker.reset();
      }
    }
    if (picker) {
      auto [closed, confirmed] = picker->draw();
      if (closed) {
        if (confirmed) {
          m_selectedAction->setConditionParam1(static_cast<float>(picker->selection()));
        }
        picker.reset();
      }
    }
    if (!m_isNewEntry && !m_tempEffectAssigned) {
      // We're not a new entry so copy our values so we can restore them if we cancel
      m_tempAction = *m_selectedAction;
      m_tempEffectAssigned = true;
    }
    {
      GroupBox skillGroup(trNOOP("Skill and Rating"), "##action_skill_rating", {-FLT_MIN, 0});
      if (skillGroup.begin()) {
        ImGui::FormLayout form("##action_skill_rating_form");
        form.addRow(trNOOP("Skill"));
        if (ImGui::Button(std::format("{}##action_skill", Database::instance()->skillNameOrId(m_selectedAction->skillId())).c_str(), {-FLT_MIN, 0})) {
          m_skillPicker.emplace(Database::instance()->skills->skills(), m_selectedAction->skillId());
          m_skillPicker->setOpen(true);
        }
        form.addRow(trNOOP("Rating"));
        if (int rating = m_selectedAction->rating(); ImGui::SpinInt("##action_rating", &rating)) {
          m_selectedAction->setRating(std::clamp(rating, 1, 9));
        }
      }
      skillGroup.end();
    }

    GroupBox conditionsGroup(trNOOP("Conditions"), "##action_conditions", {-FLT_MIN, 0});
    if (conditionsGroup.begin() && ImGui::BeginTable("##action_conditions_table", 2, ImGuiTableFlags_SizingFixedFit)) {
      ImGui::TableSetupColumn("##type", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthFixed, ImGui::GetDPIScaledValue(320));
      const ActionCondition current = m_selectedAction->conditionType();
      // A radio button picks the condition, and the controls for its parameters are next to it
      const auto row = [&](const char* label, const ActionCondition type, const float param1, const float param2, const auto& drawValue) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::RadioButton(label, current == type) && current != type) {
          m_selectedAction->setConditionParam1(param1);
          m_selectedAction->setConditionParam2(param2);
          m_selectedAction->setConditionType(type);
        }
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(m_selectedAction->conditionType() != type);
        drawValue(m_selectedAction->conditionType() == type);
        ImGui::EndDisabled();
      };
      // Two values with a separator between them, each taking half the column
      const auto range = [](const char* separator, const auto& first, const auto& second) {
        const float width = (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(separator).x - ImGui::GetStyle().ItemSpacing.x * 2) / 2;
        ImGui::SetNextItemWidth(width);
        first();
        ImGui::SameLine();
        ImGui::TextUnformatted(separator);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(width);
        second();
      };

      row(trNOOP("Always"), ActionCondition::Always, 0, 0, [](bool) {});
      row(trNOOP("Turn"), ActionCondition::Turn, 0, 0, [&](const bool active) {
        range(
            "+",
            [&] {
              if (int value = active ? static_cast<int>(m_selectedAction->conditionParam1()) : 0; ImGui::SpinInt("##action_turn_value1", &value)) {
                m_selectedAction->setConditionParam1(static_cast<float>(std::max(0, value)));
              }
            },
            [&] {
              if (int value = active ? static_cast<int>(m_selectedAction->conditionParam2()) : 0; ImGui::SpinInt("##action_turn_value2", &value)) {
                m_selectedAction->setConditionParam2(static_cast<float>(std::max(0, value)));
              }
            });
        ImGui::SameLine();
        ImGui::TextUnformatted("* X");
      });
      // HP and MP are rates from 0 to 1, shown as percentages
      const auto rateRange = [&](const char* id, const bool active) {
        range(
            "~",
            [&] {
              if (int value = active ? static_cast<int>(m_selectedAction->conditionParam1() * 100) : 0; ImGui::SliderInt(std::format("##{}_1", id).c_str(), &value, 0, 100, active ? "%d%%" : "")) {
                m_selectedAction->setConditionParam1(static_cast<float>(value) / 100.f);
              }
            },
            [&] {
              if (int value = active ? static_cast<int>(m_selectedAction->conditionParam2() * 100) : 0; ImGui::SliderInt(std::format("##{}_2", id).c_str(), &value, 0, 100, active ? "%d%%" : "")) {
                m_selectedAction->setConditionParam2(static_cast<float>(value) / 100.f);
              }
            });
      };
      row(trNOOP("HP"), ActionCondition::HP, 0, 1, [&](const bool active) { rateRange("action_hp", active); });
      row(trNOOP("MP"), ActionCondition::MP, 0, 1, [&](const bool active) { rateRange("action_mp", active); });
      row(trNOOP("State"), ActionCondition::State, 1, 0, [&](const bool active) {
        const std::string label = active ? Database::instance()->stateNameOrId(static_cast<int>(m_selectedAction->conditionParam1())) : "";
        if (ImGui::Button(std::format("{}##action_state", label).c_str(), {-FLT_MIN, 0})) {
          m_statePicker.emplace(Database::instance()->states->states(), m_selectedAction->conditionParam1());
          m_statePicker->setOpen(true);
        }
      });
      row(trNOOP("Party Level"), ActionCondition::Party_Level, 1, 0, [&](const bool active) {
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(trNOOP("or above")).x - ImGui::GetStyle().ItemSpacing.x);
        if (int value = active ? static_cast<int>(m_selectedAction->conditionParam1()) : 0; ImGui::SpinInt("##action_party_level", &value)) {
          m_selectedAction->setConditionParam1(static_cast<float>(std::clamp(value, 1, 99)));
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(trNOOP("or above"));
      });
      row(trNOOP("Switch"), ActionCondition::Switch, 1, 0, [&](const bool active) {
        const std::string label = active ? Database::instance()->switchNameOrId(static_cast<int>(m_selectedAction->conditionParam1())) : "";
        if (ImGui::Button(std::format("{}##action_switch", label).c_str(), {-FLT_MIN, 0})) {
          picker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), m_selectedAction->conditionParam1());
          picker->setOpen(true);
        }
      });
      ImGui::EndTable();
    }
    conditionsGroup.end();

    const auto button = m_dialog.end();
    if (button == ModalDialog::Button::Ok) {
      if (m_isNewEntry) {
        m_actions->push_back(m_tempAction);
      }
      m_isNewEntry = false;
      m_dialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      if (!m_isNewEntry) {
        // Restore values to their unmodified state;
        *m_selectedAction = m_tempAction;
      }
      m_isNewEntry = false;
      m_dialogOpen = false;
    }
  } else if (wasOpen && !m_dialogOpen) {
    // Closed with the title bar's close button, which cancels
    if (!m_isNewEntry) {
      // Restore values to their unmodified state;
      *m_selectedAction = m_tempAction;
    }
    m_isNewEntry = false;
  }
  m_updateTab = false;
}
