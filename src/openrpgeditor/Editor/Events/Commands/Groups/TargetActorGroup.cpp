#include "Editor/Events/Commands/Groups/TargetActorGroup.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include "orei18n.hpp"

TargetActorGroup::TargetActorGroup() { m_actorBox.setZeroText(trNOOP("Entire Party")); }

void TargetActorGroup::setup(const Type type, const int value) {
  m_type = static_cast<int>(type);
  if (type == Type::Fixed) {
    m_actorBox.setup(value);
  } else {
    m_variableBox.setup(value);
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
      m_actorBox.draw();
      ImGui::EndDisabled();
      ImGui::BeginDisabled(m_type != 1);
      m_variableBox.draw();
      ImGui::EndDisabled();
    }
  }
  group.end();
  ImGui::PopID();
}
