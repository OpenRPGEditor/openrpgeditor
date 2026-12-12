#include "Editor/Events/Commands/Groups/PicturePositionGroup.hpp"

#include "Database/Globals.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include "orei18n.hpp"

PicturePositionGroup::PicturePositionGroup(std::string title)
: m_title(std::move(title)) {}

void PicturePositionGroup::setup(const int origin, const int type, const int x, const int y) {
  m_origin = origin;
  m_type = type;
  if (type == static_cast<int>(Type::Direct)) {
    m_x = x;
    m_y = y;
  } else {
    m_xVariableBox.setup(x);
    m_yVariableBox.setup(y);
  }
}

void PicturePositionGroup::draw(const float width) {
  ImGui::PushID(this);
  GroupBox group(m_title, "##position_group", {width, 0});
  if (group.begin()) {
    ImGui::VBoxLayout layout("##position_layout", {-1, 0});
    GroupBox originGroup(trNOOP("Origin"), "##origin_group", {-1, 0});
    if (originGroup.begin()) {
      ImGui::SetNextItemWidth(-1.f);
      if (ImGui::BeginCombo("##origin", DecodeEnumName(magic_enum::enum_value<PictureOrigin>(m_origin)).c_str())) {
        for (const auto origin : magic_enum::enum_values<PictureOrigin>()) {
          const bool selected = m_origin == static_cast<int>(origin);
          if (ImGui::Selectable(DecodeEnumName(origin).c_str(), selected)) {
            m_origin = static_cast<int>(origin);
          }
          if (selected) {
            ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
    }
    originGroup.end();

    ImGui::RadioButton(trNOOP("Direct designation"), &m_type, 0);
    {
      ImGui::HBoxLayout directLayout("##direct_layout", {-1, 0});
      ImGui::Dummy({ImGui::GetFrameHeightWithSpacing(), 0});
      ImGui::BeginDisabled(m_type != 0);
      GroupBox xGroup(trNOOP("X"), "##direct_x_group", {ImGui::GetContentRegionAvail().x * 0.5f, 0});
      if (xGroup.begin()) {
        ImGui::SetNextItemWidth(-1.f);
        ImGui::SpinInt("##direct_x", &m_x, 1, 100, m_type == 0 ? nullptr : "");
      }
      xGroup.end();
      GroupBox yGroup(trNOOP("Y"), "##direct_y_group", {ImGui::GetContentRegionAvail().x, 0});
      if (yGroup.begin()) {
        ImGui::SetNextItemWidth(-1.f);
        ImGui::SpinInt("##direct_y", &m_y, 1, 100, m_type == 0 ? nullptr : "");
      }
      yGroup.end();
      ImGui::EndDisabled();
    }

    ImGui::RadioButton(trNOOP("Designation with variables"), &m_type, 1);
    {
      ImGui::HBoxLayout variableLayout("##variable_layout", {-1, 0});
      ImGui::Dummy({ImGui::GetFrameHeightWithSpacing(), 0});
      ImGui::BeginDisabled(m_type != 1);
      GroupBox xGroup(trNOOP("X"), "##variable_x_group", {ImGui::GetContentRegionAvail().x * 0.5f, 0});
      if (xGroup.begin()) {
        m_xVariableBox.draw();
      }
      xGroup.end();
      GroupBox yGroup(trNOOP("Y"), "##variable_y_group", {ImGui::GetContentRegionAvail().x, 0});
      if (yGroup.begin()) {
        m_yVariableBox.draw();
      }
      yGroup.end();
      ImGui::EndDisabled();
    }
  }
  group.end();
  ImGui::PopID();
}
