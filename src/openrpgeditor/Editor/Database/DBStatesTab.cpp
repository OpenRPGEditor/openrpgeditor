#include "Editor/Database/DBStatesTab.hpp"
#include "Database/States.hpp"
#include "Editor/App/Application.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

void DBStatesTab::draw() {
  if (!m_states) {
    return;
  }

  if (ImGui::BeginChild("#orpg_states_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_states_editor_states", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_states->count());
      const auto [selected, maximum] = m_stateList.draw(ids, m_states->count(), m_selectedState ? m_selectedState->id() : 0, [](const int id) { return Database::instance()->stateNameAndId(id); });
      if (selected) {
        selectState(m_states->state(*selected));
      }
      if (maximum) {
        const int id = m_selectedState ? m_selectedState->id() : 1;
        m_states->resize(*maximum);
        // The selected state may have been removed, the last one takes its place
        m_selectedState = nullptr;
        selectState(m_states->state(std::min(id, m_states->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_states_editor_states_state_properties") && m_selectedState) {
      if (ImGui::BeginChild("##orpg_states_state_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        drawRemovalConditions();
        drawMessages();
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_states_state_panel_right")) {
        // The note gets a third of the column, the traits the rest
        const float noteHeight = std::max(ImGui::GetDPIScaledValue(150.f), ImGui::GetContentRegionAvail().y / 3);
        m_traitsEditor.draw({-FLT_MIN, ImGui::GetContentRegionAvail().y - noteHeight - ImGui::GetStyle().ItemSpacing.y});
        GroupBox noteGroup(trNOOP("Note"), "##orpg_states_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedState->note(); ImGui::InputTextMultiline("##orpg_database_states_note", &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedState->setNote(note);
          }
        }
        noteGroup.end();
      }
      ImGui::EndChild();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBStatesTab::selectState(State* state) {
  if (state == m_selectedState) {
    return;
  }
  m_selectedState = state;
  m_traitsEditor.setTraits(state ? &state->traits() : nullptr);
  // The icon is composited again for the new state
  m_iconTexture.reset();
}

void DBStatesTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_states_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_states_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedState->name(); ImGui::InputText("##orpg_states_editor_name", &name)) {
      m_selectedState->setName(name);
    }
    form.addRow(trNOOP("Icon"));
    DBWidgets::IconField("##orpg_states_icon", m_iconTexture, m_iconSheet, m_selectedState->iconIndex(), 38);
    form.addRow(trNOOP("Restriction"));
    if (StateRestriction restriction = m_selectedState->restriction(); DBWidgets::EnumCombo("##database_state_restriction_combo", restriction)) {
      m_selectedState->setRestriction(restriction);
    }
    form.addRow(trNOOP("Priority"));
    if (int priority = m_selectedState->priority(); ImGui::SpinInt("##database_state_priority", &priority)) {
      m_selectedState->setPriority(std::clamp(priority, 0, 100));
    }
    form.addRow(trNOOP("[SV] Motion"));
    if (StateMotion motion = m_selectedState->motion(); DBWidgets::EnumCombo("##database_state_sv_motion_combo", motion)) {
      m_selectedState->setMotion(motion);
    }
    form.addRow(trNOOP("[SV] Overlay"));
    if (StateOverlay overlay = m_selectedState->overlay(); DBWidgets::EnumCombo("##database_state_sv_overlay_combo", overlay)) {
      m_selectedState->setOverlay(overlay);
    }
  }
  group.end();
}

void DBStatesTab::drawRemovalConditions() {
  GroupBox group(trNOOP("Removal Conditions"), "##orpg_states_removal_conditions", {-FLT_MIN, 0});
  if (group.begin()) {
    if (bool removeAtBattleEnd = m_selectedState->removeAtBattleEnd(); ImGui::Checkbox(trNOOP("Remove at Battle End"), &removeAtBattleEnd)) {
      m_selectedState->setRemoveAtBattleEnd(removeAtBattleEnd);
    }
    if (bool removeByRestriction = m_selectedState->removeByRestriction(); ImGui::Checkbox(trNOOP("Remove by Restriction"), &removeByRestriction)) {
      m_selectedState->setRemoveByRestriction(removeByRestriction);
    }

    ImGui::FormLayout form("##orpg_states_removal_form");
    form.addRow(trNOOP("Auto-removal Timing"));
    if (AutoRemovalTiming timing = m_selectedState->autoRemovalTiming(); DBWidgets::EnumCombo("##database_state_removal_timing_combo", timing)) {
      m_selectedState->setAutoRemovalTiming(timing);
    }
    form.addRow(trNOOP("Duration in Turns"));
    ImGui::BeginDisabled(m_selectedState->autoRemovalTiming() == AutoRemovalTiming::None);
    {
      const float width = (ImGui::CalcItemWidth() - ImGui::CalcTextSize("~").x - ImGui::GetStyle().ItemSpacing.x * 2) / 2;
      ImGui::SetNextItemWidth(width);
      if (int minTurns = m_selectedState->minTurns(); ImGui::SpinInt("##database_state_duration_turns_1", &minTurns)) {
        m_selectedState->setMinTurns(std::clamp(minTurns, 1, 9999));
      }
      ImGui::SameLine();
      ImGui::TextUnformatted("~");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(width);
      if (int maxTurns = m_selectedState->maxTurns(); ImGui::SpinInt("##database_state_duration_turns_2", &maxTurns)) {
        m_selectedState->setMaxTurns(std::clamp(maxTurns, 1, 9999));
      }
    }
    ImGui::EndDisabled();

    // The checkbox is the label of its row and enables the value next to it
    form.addRow();
    const bool removeByDamage = m_selectedState->removeByDamage();
    if (bool checked = removeByDamage; ImGui::Checkbox(trNOOP("Remove by Damage"), &checked)) {
      m_selectedState->setRemoveByDamage(checked);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::BeginDisabled(!removeByDamage);
    if (int chance = m_selectedState->chanceByDamage(); ImGui::SliderInt("##database_states_removebydamage_chance", &chance, 0, 100, removeByDamage ? "%d%%" : "")) {
      m_selectedState->setChanceByDamage(chance);
    }
    ImGui::EndDisabled();

    form.addRow();
    const bool removeByWalking = m_selectedState->removeByWalking();
    if (bool checked = removeByWalking; ImGui::Checkbox(trNOOP("Remove by Walking"), &checked)) {
      m_selectedState->setRemoveByWalking(checked);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!removeByWalking);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(trNOOP("steps")).x - ImGui::GetStyle().ItemSpacing.x);
    if (int steps = m_selectedState->stepsToRemove(); ImGui::SpinInt("##database_states_stepstoremove", &steps)) {
      m_selectedState->setStepsToRemove(std::clamp(steps, 1, 9999));
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(trNOOP("steps"));
    ImGui::EndDisabled();
  }
  group.end();
}

void DBStatesTab::drawMessages() {
  GroupBox group(trNOOP("Messages"), "##orpg_states_messages", {-FLT_MIN, 0});
  if (group.begin()) {
    // Each message follows the target's name
    const auto message = [](const char* label, const char* id, const std::string& value, const auto& set) {
      ImGui::TextUnformatted(label);
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("%s", trNOOP("(Target Name)"));
      ImGui::SameLine();
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (std::string text = value; ImGui::InputText(id, &text)) {
        set(text);
      }
    };
    message(trNOOP("If an actor is inflicted with the state:"), "##orpg_states_messages_input1", m_selectedState->message1(), [this](const std::string& text) { m_selectedState->setMessage1(text); });
    message(trNOOP("If an enemy is inflicted with the state:"), "##orpg_states_messages_input2", m_selectedState->message2(), [this](const std::string& text) { m_selectedState->setMessage2(text); });
    message(trNOOP("If the state persists:"), "##orpg_states_messages_input3", m_selectedState->message3(), [this](const std::string& text) { m_selectedState->setMessage3(text); });
    message(trNOOP("If the state is removed:"), "##orpg_states_messages_input4", m_selectedState->message4(), [this](const std::string& text) { m_selectedState->setMessage4(text); });
  }
  group.end();
}

std::optional<UndoRecord> DBStatesTab::undoRecord() const {
  if (!m_selectedState) {
    return std::nullopt;
  }
  const int id = m_selectedState->id();
  return UndoRecord::make<State>(std::format("state:{}", id), trFormat("State {:04}", id), [id] { return Database::instance()->states->state(id); });
}
