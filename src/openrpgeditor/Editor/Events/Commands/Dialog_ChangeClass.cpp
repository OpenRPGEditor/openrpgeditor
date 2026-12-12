#include "Editor/Events/Commands/Dialog_ChangeClass.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeClass::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_class_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    m_actorBox.draw();
  }
  actorGroupBox.end();

  GroupBox classGroupBox(trNOOP("Class"), "##change_class_class_group", {-1, 0});
  if (classGroupBox.begin()) {
    m_classBox.draw();
  }
  classGroupBox.end();
}

void Dialog_ChangeClass::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  // saveLevel checkbox
  ImGui::Checkbox("Save Level", &m_saveLevel);
}

void Dialog_ChangeClass::save() {
  m_command->actor = m_actorBox.id();
  m_command->classId = m_classBox.id();
  m_command->saveLevel = m_saveLevel;
}
