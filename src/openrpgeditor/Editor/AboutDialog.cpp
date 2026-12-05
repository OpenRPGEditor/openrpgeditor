#include "Editor/AboutDialog.hpp"

#include "Application.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include "ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <orei18n.hpp>

std::tuple<bool, bool> AboutDialog::draw() {
  if (!isOpen()) {
    return {!m_open, m_confirmed};
  }

  if (ImGui::Begin(std::format("{}###OREAboutDialog", trNOOP("About Open RPG Editor")).c_str(), &m_open, ImGuiWindowFlags_AlwaysAutoResize)) {
    {
      ImGui::VBoxLayout mainLayout("##about_dialog_main_layout", ImGui::GetContentRegionAvail(), 0);
      {
        ImGui::HBoxLayout headerLayout("##about_dialog_header", {-1, 0}, 0);
        headerLayout.addStretch(0.5f);
        ImGui::TextUnformatted(trNOOP("About Open RPG Editor"));
        headerLayout.addStretch(0.5f);
      }
      ImGui::PushFont(App::APP->getMonoFont());
      const auto aboutText = trNOOP(
          R"(
Open RPG Editor is an open source, drop-in replacement for RPG Maker MV/MZ.
A variety of QoL features are provided to help developers more easily create
their games using a familiar engine.


  DEVELOPERS:
    Phillip "Antidote" Stephens - Project creator, lead developer
    Nexus                       - Project co-creator, lead developer
)");
      ImGui::TextUnformatted(aboutText);
      ImGui::PopFont();

      mainLayout.addStretch();
      ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, ImGui::GetDPIScaledValue(1.5f));

      {
        ImGui::HBoxLayout buttonLayout("##about_dialog_button_layout", {-1, 0}, 0);
        buttonLayout.addStretch();
        if (const auto ret = ImGui::ButtonGroup("##about_dialog_buttons", {trNOOP("OK"), trNOOP("About ImGui")}); ret == 0) {
          setOpen(false);
        } else if (ret == 1) {
          m_showImGuiCredits = true;
        }
      }
    }
  }

  ImGui::End();
  if (m_showImGuiCredits) {
    ImGui::ShowAboutWindow(&m_showImGuiCredits);
  }

  return {!m_open, m_confirmed};
}
