#include "Editor/EventCommands/Groups/TargetActorGroup.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <orei18n.hpp>

void TargetActorGroup::setup(const Type type, const int value) {
  m_type = static_cast<int>(type);
  if (type == Type::Fixed) {
    m_actor = value;
  } else {
    m_variable = value;
  }
}

void TargetActorGroup::draw() {
  ImGui::PushID(this);
  GroupBox group(trNOOP("Actor"), "##actor_group", {-1, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##actor_layout", {-1, -1});
    {
      ImGui::VBoxLayout radiosLayout("##actor_radios", {-1, -1});
      ImGui::RadioButton(trNOOP("Fixed"), &m_type, 0);
      ImGui::RadioButton(trNOOP("Variable"), &m_type, 1);
    }
    layout.addStretch();
    {
      ImGui::VBoxLayout buttonsLayout("##actor_buttons", {-1, -1});
      ImGui::BeginDisabled(m_type != 0);
      ImGui::PushID("##actor_fixed");
      const std::string actorText = m_actor == 0 ? trNOOP("Entire Party") : Database::instance()->actorNameAndId(m_actor);
      if (ImGui::EllipsesButton(m_type == 0 ? actorText.c_str() : "", {-1, 0})) {
        m_actorPicker.emplace(Database::instance()->actors->actorList(), m_actor);
        m_actorPicker->setUseDummyEntry(trNOOP("Entire Party"));
        m_actorPicker->setOpen(true);
      }
      ImGui::PopID();
      ImGui::EndDisabled();

      ImGui::BeginDisabled(m_type != 1);
      ImGui::PushID("##actor_variable");
      if (ImGui::EllipsesButton(m_type == 1 ? Database::instance()->variableNameAndId(m_variable).c_str() : "", {-1, 0})) {
        m_variablePicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), m_variable);
        m_variablePicker->setOpen(true);
      }
      ImGui::PopID();
      ImGui::EndDisabled();
    }
  }
  group.end();

  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
  if (m_variablePicker) {
    if (const auto [closed, confirmed] = m_variablePicker->draw(); closed) {
      if (confirmed) {
        m_variable = m_variablePicker->selection();
      }
      m_variablePicker.reset();
    }
  }
  ImGui::PopID();
}
