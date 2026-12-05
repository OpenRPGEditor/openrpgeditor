#include "Editor/EventCommands/Dialog_FadeoutBGS.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_FadeoutBGS::drawContents() { m_durationGroup.draw(); }

void Dialog_FadeoutBGS::save() { m_command->duration = m_durationGroup.duration(); }
