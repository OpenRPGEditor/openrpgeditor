#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeBlendMode.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"

#include "imgui.h"
#include <tuple>

std::tuple<bool, bool> Dialog_MovementChangeBlendMode::draw() {
  if (isOpen()) {
    ImGui::OpenPopup(m_dialogId.c_str());
  }
  ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2{105, 95}, ImGuiCond_Appearing);
  if (ImGui::BeginPopupModal(m_dialogId.c_str(), &m_open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) {

    ImGui::SeparatorText("Blend");
    ImGui::PushItemWidth((75));
    ImGui::EnumCombo<Blend>("##showpicture_blendmode", m_blendMode);

    if (ImGui::Button("OK")) {
      m_confirmed = true;
      command->mode = static_cast<Blend>(m_blendMode);
      ImGui::CloseCurrentPopup();
      setOpen(false);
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
