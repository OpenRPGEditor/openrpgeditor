#include "Editor/Events/Commands/Dialog_RecoverAll.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_RecoverAll::drawContents() { m_actorGroup.draw(); }

void Dialog_RecoverAll::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->value = m_actorGroup.value();
}
