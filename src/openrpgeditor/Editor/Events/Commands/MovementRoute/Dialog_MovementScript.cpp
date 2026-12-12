#include "Editor/Events/Commands/MovementRoute/Dialog_MovementScript.hpp"
#include "Editor/App/Application.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/App/Log.hpp"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <tuple>

std::tuple<bool, bool> Dialog_MovementScript::draw() {
  TextEditor::DrawPickers();
  if (isOpen()) {
    ImGui::OpenPopup(m_dialogId.c_str());
    // SetOpen(false);
  }
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2{ImGui::GetDPIScaledValue(1400), 600}, ImGuiCond_Appearing);
  if (ImGui::BeginPopupModal(m_dialogId.c_str(), &m_open)) {

    static ImGuiInputTextFlags flags = ImGuiInputTextFlags_AllowTabInput;
    m_textEditor.DrawPanel("##no_title", false, false, ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y);
    if (ImGui::Button("OK")) {
      auto script = m_textEditor.GetText();
      std::vector<std::string> scripts = splitString(script, '\n');

      command->script = scripts.front();
      ImGui::CloseCurrentPopup();
      setOpen(false);
      m_confirmed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      ImGui::CloseCurrentPopup();
      setOpen(false);
    }

    ImGui::EndPopup();
  }

  return std::make_tuple(!m_open, m_confirmed);
}
