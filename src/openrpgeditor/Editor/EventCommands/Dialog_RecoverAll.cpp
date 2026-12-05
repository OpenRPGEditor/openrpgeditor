#include "Editor/EventCommands/Dialog_RecoverAll.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_RecoverAll::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##recover_all_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    {
      ImGui::HBoxLayout actorLayout("##recover_all_actor_layout");
      {
        ImGui::VBoxLayout actorSourceLayout("##recover_all_actor_source_layout", {-1, -1});
        ImGui::RadioButton(trNOOP("Fixed"), &m_source, 0);
        ImGui::RadioButton(trNOOP("Variable"), &m_source, 1);
      }

      {
        ImGui::VBoxLayout sourceLayout("##recover_all_source_layout", {-1, -1});
        // Actor Button
        ImGui::BeginDisabled(m_source != 0);
        ImGui::SetNextItemWidth(-1);
        std::string text = m_source != 0 ? "##recover_all_actor_empty" : Database::instance()->actorNameAndId(m_actor);
        ImGui::PushID("##recover_all_selection_actor");
        if (ImGui::EllipsesButton(text.c_str(), ImVec2{-1, 0})) {
          m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
          m_actorPicker->setUseDummyEntry(trNOOP("Entire Party"));
          m_actorPicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();

        // Variable Button
        ImGui::BeginDisabled(m_source != 1);
        ImGui::SetNextItemWidth(100);
        text = m_source != 1 ? "##recover_all_variable_empty" : Database::instance()->variableNameAndId(m_variable);
        ImGui::PushID("##recover_all_variable");
        if (ImGui::EllipsesButton(text.c_str(), ImVec2{-1, 0})) {
          m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variable);
          m_variablePicker->setOpen(true);
        }
        ImGui::PopID();
        ImGui::EndDisabled();
      }
    }
  }
  actorGroupBox.end();
}

void Dialog_RecoverAll::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_source);
  if (m_command->comparison == ActorComparisonSource::Fixed) {
    m_command->value = m_actor;
  } else {
    m_command->value = m_variable;
  }
}

void Dialog_RecoverAll::drawPickers() {
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variable = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
  if (m_actorPicker) {
    auto [closed, confirmed] = m_actorPicker->draw();
    if (closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
}