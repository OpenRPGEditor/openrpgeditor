#include "Editor/Database/DBMappingsTab.hpp"
#include "Database/Skills.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

#include "imgui.h"

void DBMappingsTab::draw() {
  // The dialog comes first so what it changes shows up in the same frame
  drawChangeMaximumDialog();

  const auto calc = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV");
  ImGui::BeginChild("##orpg_mappings_editor_tab");
  {
    if (ImGui::BeginTabBar("##orpg_mappings_editor_tabs")) {

      if (ImGui::BeginTabItem(trNOOP("Variables"))) {
        if (m_selectedTab != 0) {
          if (!m_reference_left.empty()) {
            m_reference_left.clear();
            m_reference_right.clear();
          }
          m_selectedTab = 0;
        }

        drawVariables();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem(trNOOP("Switches"))) {
        if (m_selectedTab != 1) {
          if (!m_reference_left.empty()) {
            m_reference_left.clear();
            m_reference_right.clear();
          }
          m_selectedTab = 1;
        }
        drawSwitches();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem(trNOOP("Common Events"))) {
        if (m_selectedTab != 2) {
          if (!m_reference_left.empty()) {
            m_reference_left.clear();
            m_reference_right.clear();
          }
          m_selectedTab = 2;
        }
        drawCommons();
        ImGui::EndTabItem();
      }
      // if (ImGui::TabItemButton("E", ImGuiTabItemFlags_NoReorder)) {}
      ImGui::EndTabBar();
    }
    ImGui::EndChild();
  }
}
void DBMappingsTab::drawCommons() {
  const auto calc = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV");
  ImGui::BeginChild("##orpg_mapping_header_commons");
  {
    drawNameEditor("##orpg_mapping_commonevent_name", m_common_string, m_selectedCommon != 0,
                   [this](const std::string& name) { Database::instance()->commonEvents->event(m_selectedCommon)->setName(name); });
    GroupBox fromGroup(trNOOP("Move From"), "##orpg_mapping_panel_left_commons_group", {ImGui::GetContentRegionAvail().x / 2, -FLT_MIN});
    if (fromGroup.begin()) {
      ImGui::BeginChild("##orpg_mapping_panel_left_commons", {-FLT_MIN, -FLT_MIN}, ImGuiChildFlags_FrameStyle);
      {

        int index{0};
        for (auto& common : Database::instance()->commonEvents->events()) {
          if (index > 0) {
            bool isStyle{false};
            if (std::find(m_reference_left.begin(), m_reference_left.end(), index) != m_reference_left.end()) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              isStyle = true;
            }
            bool isFormatted{false};
            if (isUnicodeFormatting(common.value().name())) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              isFormatted = true;
            }

            if (ImGui::Selectable(std::format("{}##orpg_mappings_{}_commons", std::format("#{:04} {}", common->id(), common.value().name()), index).c_str(),
                                  m_selectedCommon == index || isStyle || isFormatted)) {
              m_selectedCommon = index;
              m_common_string = common.value().name();
            }
            if (isStyle || isFormatted) {
              ImGui::PopStyleColor(3);
            }
          }

          ImGuiDragDropFlags src_flags = 0;
          src_flags |= ImGuiDragDropFlags_SourceNoDisableHover;     // Keep the source displayed as hovered
          src_flags |= ImGuiDragDropFlags_SourceNoHoldToOpenOthers; // Because our dragging is local, we disable the feature of opening foreign treenodes/tabs while dragging
          // src_flags |= ImGuiDragDropFlags_SourceNoPreviewTooltip; // Hide the tooltip
          if (ImGui::BeginDragDropSource(src_flags)) {
            if (!(src_flags & ImGuiDragDropFlags_SourceNoPreviewTooltip))
              ImGui::Text("Moving");
            ImGui::SetDragDropPayload("CommonList", &index, sizeof(int));
            ImGui::EndDragDropSource();
          }
          index++;
        }
      }
      ImGui::EndChild();
    }
    fromGroup.end();
    ImGui::SameLine();
    GroupBox toGroup(trNOOP("Move To"), "##orpg_mapping_switch_panel_right_commons_group", {-FLT_MIN, -FLT_MIN});
    if (toGroup.begin()) {
      ImGui::BeginChild("##orpg_mapping_switch_panel_right_commons", {-FLT_MIN, -FLT_MIN}, ImGuiChildFlags_FrameStyle);
      {

        int index{0};
        for (auto& common : Database::instance()->commonEvents->events()) {
          if (index > 0) {

            bool isStyle{false};
            if (std::find(m_reference_right.begin(), m_reference_right.end(), index) != m_reference_right.end()) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              isStyle = true;
            }
            bool isFormatted{false};
            if (isUnicodeFormatting(common.value().name())) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              isFormatted = true;
            }
            if (ImGui::Selectable(std::format("{}##orpg_mappings_{}_commons", std::format("#{:04} {}", common->id(), common.value().name()), index).c_str(),
                                  m_selectedCommon == index || isStyle || isFormatted)) {
              m_selectedCommon = index;
              m_common_string = common.value().name();
            }
            if (isStyle || isFormatted) {
              ImGui::PopStyleColor(3);
            }
          }
          if (ImGui::BeginDragDropTarget()) {
            ImGuiDragDropFlags target_flags = 0;
            // target_flags |= ImGuiDragDropFlags_AcceptBeforeDelivery; // Don't wait until the delivery (release mouse button on a target) to do something
            //  target_flags |= ImGuiDragDropFlags_AcceptNoDrawDefaultRect; // Don't display the yellow rectangle
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CommonList", target_flags)) {
              int move_from = *static_cast<const int*>(payload->Data);
              int move_to = index;
              reference_from.findAllReferences(move_from, SearchType::CommonEvent);
              reference_to.findAllReferences(move_to, SearchType::CommonEvent);

              m_reference_left.push_back(move_from);
              m_reference_right.push_back(move_to);
              for (auto& cmd : reference_from.getCommands()) {
                cmd.getCommand()->setReference(move_from, -1, SearchType::CommonEvent);
              }
              for (auto& cmd : reference_from.getCommons()) {
                cmd.getCommand()->setReference(move_from, -1, SearchType::CommonEvent);
              }

              for (auto& cmd : reference_to.getCommands()) {
                cmd.getCommand()->setReference(move_to, move_from, SearchType::CommonEvent);
              }
              for (auto& cmd : reference_to.getCommons()) {
                cmd.getCommand()->setReference(move_to, move_from, SearchType::CommonEvent);
              }

              for (auto& cmd : reference_from.getCommands()) {
                cmd.getCommand()->setReference(-1, move_to, SearchType::CommonEvent);
              }
              for (auto& cmd : reference_from.getCommons()) {
                cmd.getCommand()->setReference(-1, move_to, SearchType::CommonEvent);
              }
              Database::instance()->commonEvents->swapReference(move_from, move_to);
              Database::instance()->gameConstants->swap(move_from, move_to, Database::instance()->gameConstants->commonEvents);
            }
            ImGui::EndDragDropTarget();
          }
          index++;
        }
      }
      ImGui::EndChild();
    }
    toGroup.end();
  }
  ImGui::EndChild();
}
void DBMappingsTab::drawSwitches() {

  const auto calc = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV");
  ImGui::BeginChild("##orpg_mapping2_header_switches", {0, -ImGui::GetFrameHeightWithSpacing()});
  {
    drawNameEditor("##orpg_mapping_switch_name", m_switch_string, m_selectedSwitch != 0, [this](const std::string& name) { m_system->setSwitch(m_selectedSwitch, name); });
    GroupBox fromGroup(trNOOP("Move From"), "##orpg_mapping2_switches_panel_left_switches_group", {ImGui::GetContentRegionAvail().x / 2, -FLT_MIN});
    if (fromGroup.begin()) {
      ImGui::BeginChild("##orpg_mapping2_switches_panel_left_switches", {-FLT_MIN, -FLT_MIN}, ImGuiChildFlags_FrameStyle);
      {

        int index{0};
        for (auto& sw : m_system->switches()) {
          if (index > 0) {

            bool isStyle{false};
            if (std::ranges::find(m_reference_left, index) != m_reference_left.end()) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              isStyle = true;
            }
            bool isFormatted{false};
            if (isUnicodeFormatting(sw)) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              isFormatted = true;
            }

            if (ImGui::Selectable(std::format("{}##orpg_mappings2_{}_switches", std::format("#{:04} {}", index, sw), index).c_str(), m_selectedSwitch == index || isStyle || isFormatted)) {
              m_selectedSwitch = index;
              m_switch_string = sw;
            }
            if (isStyle || isFormatted) {
              ImGui::PopStyleColor(3);
            }
          }

          ImGuiDragDropFlags src_flags = 0;
          src_flags |= ImGuiDragDropFlags_SourceNoDisableHover;     // Keep the source displayed as hovered
          src_flags |= ImGuiDragDropFlags_SourceNoHoldToOpenOthers; // Because our dragging is local, we disable the feature of opening foreign treenodes/tabs while dragging
          if (ImGui::BeginDragDropSource(src_flags)) {
            if (!(src_flags & ImGuiDragDropFlags_SourceNoPreviewTooltip))
              ImGui::Text("Moving");
            ImGui::SetDragDropPayload("SwitchList", &index, sizeof(int));
            ImGui::EndDragDropSource();
          }
          index++;
        }
      }
      ImGui::EndChild();
    }
    fromGroup.end();
    ImGui::SameLine();
    GroupBox toGroup(trNOOP("Move To"), "##orpg_mapping2_switch_panel_right_switches_group", {-FLT_MIN, -FLT_MIN});
    if (toGroup.begin()) {
      ImGui::BeginChild("##orpg_mapping2_switch_panel_right_switches", {-FLT_MIN, -FLT_MIN}, ImGuiChildFlags_FrameStyle);
      {

        int index{0};
        for (auto& sw : m_system->switches()) {
          if (index > 0) {
            bool isStyle{false};
            if (std::ranges::find(m_reference_right, index) != m_reference_right.end()) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              isStyle = true;
            }
            bool isFormatted{false};
            if (isUnicodeFormatting(sw)) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              isFormatted = true;
            }
            if (ImGui::Selectable(std::format("{}##orpg_mappings2_switch_{}_switches", std::format("#{:04} {}", index, sw), index).c_str(), m_selectedSwitch == index || isStyle || isFormatted)) {
              m_selectedSwitch = index;
              m_switch_string = sw;
            }
            if (isStyle || isFormatted) {
              ImGui::PopStyleColor(3);
            }
          }
          if (ImGui::BeginDragDropTarget()) {
            ImGuiDragDropFlags target_flags = 0;
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("SwitchList", target_flags)) {
              int move_from = *static_cast<const int*>(payload->Data);
              int move_to = index;

              reference_from.findAllReferences(move_from, SearchType::Switch);
              reference_to.findAllReferences(move_to, SearchType::Switch);

              m_reference_left.push_back(move_from);
              m_reference_right.push_back(move_to);

              // Reference 1 => Temp Id
              for (auto& ev : reference_from.getEvents()) {
                ev.getEvent().setEventReference(ev.getPage(), move_from, -1, SearchType::Switch);
              }
              for (auto& cmd : reference_from.getCommands()) {
                cmd.getCommand()->setReference(move_from, -1, SearchType::Switch);
              }
              for (auto& cmd : reference_from.getCommons()) {
                if (cmd.getStep() == -2) {
                  Database::instance()->commonEvents->event(cmd.getCommonEventId())->setReference(move_from, -1, SearchType::Switch);
                } else {
                  cmd.getCommand()->setReference(move_from, -1, SearchType::Switch);
                }
              }

              // Reference 2 => Reference 1
              for (auto& ev : reference_from.getEvents()) {
                ev.getEvent().setEventReference(ev.getPage(), move_to, move_from, SearchType::Switch);
              }

              for (auto& cmd : reference_to.getCommands()) {
                cmd.getCommand()->setReference(move_to, move_from, SearchType::Switch);
              }
              for (auto& cmd : reference_to.getCommons()) {
                if (cmd.getStep() == -2) {
                  Database::instance()->commonEvents->event(cmd.getCommonEventId())->setReference(move_to, move_from, SearchType::Switch);
                } else {
                  cmd.getCommand()->setReference(move_to, move_from, SearchType::Switch);
                }
              }

              // Reference 1 => Reference 2
              for (auto& ev : reference_from.getEvents()) {
                ev.getEvent().setEventReference(ev.getPage(), -1, move_to, SearchType::Switch);
              }

              for (auto& cmd : reference_from.getCommands()) {
                cmd.getCommand()->setReference(-1, move_to, SearchType::Switch);
              }
              for (auto& cmd : reference_from.getCommons()) {
                if (cmd.getStep() == -2) {
                  Database::instance()->commonEvents->event(cmd.getCommonEventId())->setReference(-1, move_to, SearchType::Switch);
                } else {
                  cmd.getCommand()->setReference(-1, move_to, SearchType::Switch);
                }
              }

              Database::instance()->system->swapSwitchReference(move_from, move_to);
              Database::instance()->gameConstants->swap(move_from, move_to, Database::instance()->gameConstants->switches);
            }
            ImGui::EndDragDropTarget();
          }
          index++;
        }
      }
      ImGui::EndChild();
    }
    toGroup.end();
  }
  ImGui::EndChild();

  if (ImGui::Button(trNOOP("Change Maximum..."))) {
    m_maximumKind = MaximumKind::Switches;
    m_editMaximum = static_cast<int>(m_system->switches().size()) - 1;
    m_maximumDialogOpen = true;
  }
}
void DBMappingsTab::drawVariables() {
  const auto calc = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV");
  ImGui::BeginChild("##orpg_mapping2_header_variables", {0, -ImGui::GetFrameHeightWithSpacing()});
  {
    drawNameEditor("##orpg_mapping_variable_name", m_variable_string, m_selectedVariable != 0, [this](const std::string& name) { m_system->setVariable(m_selectedVariable, name); });
    GroupBox fromGroup(trNOOP("Move From"), "##orpg_mapping2_panel_left_variables_group", {ImGui::GetContentRegionAvail().x / 2, -FLT_MIN});
    if (fromGroup.begin()) {
      ImGui::BeginChild("##orpg_mapping2_panel_left_variables", {-FLT_MIN, -FLT_MIN}, ImGuiChildFlags_FrameStyle);
      {

        int index{0};
        for (auto& variable : m_system->variables()) {
          if (index > 0) {
            bool isStyle{false};
            if (std::ranges::find(m_reference_left, index) != m_reference_left.end()) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1.0f, 0.0f, 0.0f, 0.43f));
              isStyle = true;
            }
            bool isFormatted{false};
            if (isUnicodeFormatting(variable)) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              isFormatted = true;
            }
            if (ImGui::Selectable(std::format("{}##orpg_mappings2_variable_{}_variables", std::format("#{:04} {}", index, variable), index).c_str(),
                                  m_selectedVariable == index || isStyle || isFormatted)) {
              m_selectedVariable = index;
              m_variable_string = variable;
            }
            if (isStyle || isFormatted) {
              ImGui::PopStyleColor(3);
            }
          }

          ImGuiDragDropFlags src_flags = 0;
          src_flags |= ImGuiDragDropFlags_SourceNoDisableHover;     // Keep the source displayed as hovered
          src_flags |= ImGuiDragDropFlags_SourceNoHoldToOpenOthers; // Because our dragging is local, we disable the feature of opening foreign treenodes/tabs while dragging
          // src_flags |= ImGuiDragDropFlags_SourceNoPreviewTooltip; // Hide the tooltip
          if (ImGui::BeginDragDropSource(src_flags)) {
            if (!(src_flags & ImGuiDragDropFlags_SourceNoPreviewTooltip))
              ImGui::Text("Moving");
            ImGui::SetDragDropPayload("VariableList", &index, sizeof(int));
            ImGui::EndDragDropSource();
          }
          index++;
        }
      }
      ImGui::EndChild();
    }
    fromGroup.end();
    ImGui::SameLine();
    GroupBox toGroup(trNOOP("Move To"), "##orpg_mapping2_panel_right_variables_group", {-FLT_MIN, -FLT_MIN});
    if (toGroup.begin()) {
      ImGui::BeginChild("##orpg_mapping2_panel_right_variables", {-FLT_MIN, -FLT_MIN}, ImGuiChildFlags_FrameStyle);
      {

        int index{0};
        for (auto& variable : m_system->variables()) {
          if (index > 0) {
            bool isStyle{false};
            if (std::find(m_reference_right.begin(), m_reference_right.end(), index) != m_reference_right.end()) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 1.0f, 0.0f, 0.43f));
              isStyle = true;
            }
            bool isFormatted{false};
            if (isUnicodeFormatting(variable)) {
              ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.110f, 0.153f, 0.173f, 1.0f));
              isFormatted = true;
            }
            if (ImGui::Selectable(std::format("{}##orpg_mappings2_{}_variables", std::format("#{:04} {}", index, variable), index).c_str(), m_selectedVariable == index || isStyle || isFormatted)) {
              m_selectedVariable = index;
              m_variable_string = variable;
            }
            if (isStyle || isFormatted) {
              ImGui::PopStyleColor(3);
            }
          }
          if (ImGui::BeginDragDropTarget()) {
            ImGuiDragDropFlags target_flags = 0;
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("VariableList", target_flags)) {
              int move_from = *static_cast<const int*>(payload->Data);
              int move_to = index;
              reference_from.findAllReferences(move_from, SearchType::Variable);
              reference_to.findAllReferences(move_to, SearchType::Variable);

              m_reference_left.push_back(move_from);
              m_reference_right.push_back(move_to);

              for (auto& cmd : reference_from.getCommands()) {
                cmd.getCommand()->setReference(move_from, -1, SearchType::Variable);
              }
              for (auto& cmd : reference_from.getCommons()) {
                cmd.getCommand()->setReference(move_from, -1, SearchType::Variable);
              }

              for (auto& cmd : reference_to.getCommands()) {
                cmd.getCommand()->setReference(move_to, move_from, SearchType::Variable);
              }
              for (auto& cmd : reference_to.getCommons()) {
                cmd.getCommand()->setReference(move_to, move_from, SearchType::Variable);
              }

              for (auto& cmd : reference_from.getCommands()) {
                cmd.getCommand()->setReference(-1, move_to, SearchType::Variable);
              }
              for (auto& cmd : reference_from.getCommons()) {
                cmd.getCommand()->setReference(-1, move_to, SearchType::Variable);
              }

              Database::instance()->system->swapVariableReference(move_from, move_to);
              Database::instance()->gameConstants->swap(move_from, move_to, Database::instance()->gameConstants->variables);
            }
            ImGui::EndDragDropTarget();
          }
          index++;
        }
      }
      ImGui::EndChild();
    }
    toGroup.end();
  }
  ImGui::EndChild();

  if (ImGui::Button(trNOOP("Change Maximum..."))) {
    m_maximumKind = MaximumKind::Variables;
    m_editMaximum = static_cast<int>(m_system->variables().size()) - 1;
    m_maximumDialogOpen = true;
  }
}
void DBMappingsTab::drawNameEditor(const char* id, std::string& name, const bool enabled, const std::function<void(const std::string&)>& setName) {
  GroupBox group(trNOOP("Name"), std::format("{}_group", id), {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::BeginDisabled(!enabled);
    ImGui::HBoxLayout layout(std::format("{}_layout", id).c_str(), {ImGui::GetContentRegionAvail().x, 0});
    ImGui::SetNextItemWidth(layout.addWidget(1.f));
    if (ImGui::InputText(id, &name)) {
      setName(name);
    }
    layout.addWidget();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
      ImGui::TextUnformatted(GetFormattingHelpText().data());
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
    // Appends the formatting character, right clicking picks which one
    layout.addWidget();
    if (ImGui::Button(std::format("{}##{}_unicode", m_unicodes.at(m_selectedUnicode), id).c_str(), {ImGui::GetFrameHeight(), ImGui::GetFrameHeight()})) {
      name += m_unicodes.at(m_selectedUnicode);
      setName(name);
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      ImGui::OpenPopup("unicodePopup");
    }
    ImGui::EndDisabled();

    if (ImGui::BeginPopup("unicodePopup")) {
      ImGui::SeparatorText(trNOOP("Unicodes"));
      for (int i = 0; i < static_cast<int>(m_unicodes.size()); i++) {
        if (ImGui::Selectable(m_unicodes.at(i).data())) {
          m_selectedUnicode = i;
        }
      }
      ImGui::EndPopup();
    }
  }
  group.end();
}

void DBMappingsTab::drawChangeMaximumDialog() {
  if (!m_maximumDialogOpen) {
    return;
  }

  if (m_maximumDialog.begin(trNOOP("Change Maximum"), m_maximumDialogOpen)) {
    GroupBox group(trNOOP("Maximum"), "##mappings_change_maximum_group", {-FLT_MIN, 0});
    if (group.begin()) {
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::SpinInt("##mappings_change_maximum_value", &m_editMaximum)) {
        m_editMaximum = std::clamp(m_editMaximum, 1, 5000);
      }
      ImGui::TextDisabled("%s", m_maximumKind == MaximumKind::Switches ? trNOOP("Switches past the new maximum are removed.") : trNOOP("Variables past the new maximum are removed."));
    }
    group.end();

    if (const auto button = m_maximumDialog.end(); button == ModalDialog::Button::Ok) {
      // Index 0 is unused, so a maximum of N is N + 1 entries
      if (m_maximumKind == MaximumKind::Switches) {
        auto switches = m_system->switches();
        switches.resize(m_editMaximum + 1);
        m_system->setSwitches(switches);
        m_selectedSwitch = std::min(m_selectedSwitch, m_editMaximum);
      } else {
        auto variables = m_system->variables();
        variables.resize(m_editMaximum + 1);
        m_system->setVariables(variables);
        m_selectedVariable = std::min(m_selectedVariable, m_editMaximum);
      }
      m_maximumDialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_maximumDialogOpen = false;
    }
  }
}

bool DBMappingsTab::isUnicodeFormatting(const std::string& text) {
  if (text.contains("\u25bc")) {
    return true;
  }
  return false;
}

std::optional<UndoRecord> DBMappingsTab::undoRecord() const {
  // Every tab that edits System shares its record, so switching between them doesn't start a new step
  return UndoRecord::make<System>("system", tr("Switches and Variables"), [] { return &Database::instance()->system.value(); });
}
