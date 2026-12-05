#include "Editor/EventCommands/Dialog_ChangeWindowColor.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <tuple>

std::tuple<bool, bool> Dialog_ChangeWindowColor::draw() {
  if (isOpen()) {
    ImGui::OpenPopup("###ChangeWindowColor");
  }
  const auto maxSize = ImVec2{(ImGui::CalcTextSize("#").x * 60) + (ImGui::GetStyle().FramePadding.x * 2), (ImGui::GetFrameHeightWithSpacing() * 10) + (ImGui::GetStyle().FramePadding.y * 2)};
  ImGui::SetNextWindowSize(maxSize, ImGuiCond_Appearing);
  ImGui::SetNextWindowSizeConstraints(maxSize, {FLT_MAX, FLT_MAX});
  if (ImGui::BeginPopupModal(std::format("{}###ChangeWindowColor", m_dialogId).c_str(), &m_open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) {
    {
      ImGui::VBoxLayout mainLayout("##change_window_color_main_layout", ImGui::GetContentRegionAvail());
      m_colorPicker.draw({ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x, (ImGui::GetContentRegionAvail().y * .8f)});
      mainLayout.addStretch();
      ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5));
      {
        ImGui::HBoxLayout buttonLayout("##change_window_color_dialog_buttons", {-1, -1});
        buttonLayout.addStretch();
        if (const auto ret = ImGui::ButtonGroup("##change_window_color_dialog_buttons", {trNOOP("OK"), trNOOP("Cancel")}); ret == 0) {
          m_confirmed = true;
          command->r = m_colorPicker.r();
          command->g = m_colorPicker.g();
          command->b = m_colorPicker.b();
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
