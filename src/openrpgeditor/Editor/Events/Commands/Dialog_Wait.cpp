#include "Editor/Events/Commands/Dialog_Wait.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_Wait::drawContents() { m_durationGroup.draw(); }

void Dialog_Wait::save() { m_command->duration = m_durationGroup.duration(); }
