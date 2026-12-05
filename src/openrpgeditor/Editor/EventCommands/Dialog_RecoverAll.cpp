#include "Editor/EventCommands/Dialog_RecoverAll.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_RecoverAll::drawContents() { m_actorGroup.draw(); }

void Dialog_RecoverAll::save() {
  m_command->comparison = static_cast<ActorComparisonSource>(m_actorGroup.type());
  m_command->value = m_actorGroup.value();
}
