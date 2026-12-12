#include "Editor/Project/Templates/Dialog/TemplateName.hpp"
#include "Database/Templates.hpp"
#include "Editor/App/Application.hpp"
#include <misc/cpp/imgui_stdlib.h>

#include "imgui.h"

void TemplateName::draw() {
  ImGui::SetNextWindowSize(ImVec2{500, 130}, ImGuiCond_Once);
  if (ImGui::Begin("Template Properties", &m_open,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize)) {
    ImGui::Text("Template Name:");
    ImGui::SetNextItemWidth(400);
    ImGui::InputText("##orpg_templates_rename", &m_templateName);

    ImGui::BeginGroup();
    {
      if (ImGui::Button("OK")) {
        m_template->setName(m_templateName);
        m_hasChanges = true;
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::EndGroup();
  }
  ImGui::End();
};