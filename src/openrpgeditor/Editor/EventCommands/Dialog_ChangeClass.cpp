#include "Editor/EventCommands/Dialog_ChangeClass.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeClass::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_class_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    ImGui::PushID("##change_class_actor");
    if (ImGui::EllipsesButton(Database::instance()->actorNameAndId(m_actor).c_str(), ImVec2{-1, 0})) {
      m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
      m_actorPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  actorGroupBox.end();

  GroupBox classGroupBox(trNOOP("Class"), "##change_class_class_group", {-1, 0});
  if (classGroupBox.begin()) {
    ImGui::PushID("##change_class_classid");
    if (ImGui::EllipsesButton(Database::instance()->classNameAndId(m_class).c_str(), ImVec2{-1, 0})) {
      m_classPicker = ClassPicker(Database::instance()->classes->classes(), m_class);
      m_classPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  classGroupBox.end();
}

void Dialog_ChangeClass::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  // saveLevel checkbox
  ImGui::Checkbox("Save Level", &m_saveLevel);
}

void Dialog_ChangeClass::save() {
  m_command->actor = m_actor;
  m_command->classId = m_class;
  m_command->saveLevel = m_saveLevel;
}

void Dialog_ChangeClass::drawPickers() {
  if (m_actorPicker) {
    if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
      }
      m_actorPicker.reset();
    }
  }
  if (m_classPicker) {
    if (const auto [closed, confirmed] = m_classPicker->draw(); closed) {
      if (confirmed) {
        m_class = m_classPicker->selection();
      }
      m_classPicker.reset();
    }
  }
}