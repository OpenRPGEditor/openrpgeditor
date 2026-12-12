#include "Editor/Events/Commands/MovementRoute/Dialog_MovementJump.hpp"
#include "Editor/App/Application.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include "Editor/Widgets/GroupBox.hpp"
#include <tuple>

std::tuple<bool, bool> Dialog_MovementJump::draw() {
  if (isOpen()) {
    ImGui::OpenPopup("###MovementJump");
  }
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  const auto maxSize = ImVec2{(ImGui::CalcTextSize("#").x * 30) + (ImGui::GetStyle().FramePadding.x * 2), (ImGui::GetFrameHeightWithSpacing() * 6) + (ImGui::GetStyle().FramePadding.y * 2)};
  ImGui::SetNextWindowSize(maxSize, ImGuiCond_Appearing);
  ImGui::SetNextWindowSizeConstraints(maxSize, {FLT_MAX, FLT_MAX});
  if (ImGui::BeginPopupModal(std::format("{}###MovementJump", m_dialogId).c_str(), &m_open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) {
    {
      ImGui::VBoxLayout mainLayout("##movejump_main_layout", ImGui::GetContentRegionAvail(), 0);
      {
        ImGui::HBoxLayout innerLayout("##movement_jump_inner_layout", {-1, 0}, 0);
        GroupBox xGroupBox(trNOOP("X"), "##movejump_x_label_group", {ImGui::GetContentRegionAvail().x * 0.5f, 0});
        if (xGroupBox.begin()) {
          ImGui::SetNextItemWidth(-1);
          ImGui::InputInt("##movejump_x", &m_jumpX);
        }
        xGroupBox.end();
        GroupBox yGroupBox(trNOOP("Y"), "##movejump_y_label_group", {-1, 0});

        if (yGroupBox.begin()) {
          ImGui::SetNextItemWidth(-1);
          ImGui::InputInt("##movejump_y", &m_jumpY);
        }
        yGroupBox.end();
      }
      mainLayout.addStretch();
      ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5f));
      {
        ImGui::HBoxLayout buttonLayout("##movejump_buttons_layout", {-1, -1}, 0);
        buttonLayout.addStretch();
        ImGui::SetNextItemWidth(-1);
        if (const auto ret = ImGui::ButtonGroup("##movejump_buttons", {trNOOP("OK"), trNOOP("Cancel")}); ret == 0) {
          m_confirmed = true;
          m_command->x = m_jumpX;
          m_command->y = m_jumpY;
          ImGui::CloseCurrentPopup();
          setOpen(false);
        } else if (ret == 1) {
          ImGui::CloseCurrentPopup();
          setOpen(false);
        }
      }
    }
    ImGui::EndPopup();
  }

  return std::make_tuple(!m_open, m_confirmed);
}
