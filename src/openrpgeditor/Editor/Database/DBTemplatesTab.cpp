#include "Editor/Database/DBTemplatesTab.hpp"
#include "Database/Templates.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/MainWindow.hpp"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <cstring>
#include <format>
#include <ImGuiNotify.hpp>
#include "orei18n.hpp"

void DBTemplatesTab::draw() {
  // TODO: Fix pointer assumptions
  if (!ImGui::BeginChild("##orpg_templates_editor")) {
    ImGui::EndChild();
    return;
  }

  {
    // The template being edited, with the buttons that add, remove and save templates
    ImGui::HBoxLayout layout("##orpg_templates_toolbar", {ImGui::GetContentRegionAvail().x, 0});
    ImGui::SetNextItemWidth(layout.addWidget(1.f));
    if (ImGui::BeginCombo("##orpg_database_templates_templatelist", m_selection < m_templates->templates.size() ? m_templates->templates.at(m_selection).name().c_str() : "")) {
      for (int index = 0; index < static_cast<int>(m_templates->templates.size()); ++index) {
        const bool selected = m_selection == index;
        if (ImGui::Selectable(std::format("{}##{}", m_templates->templates.at(index).name(), index).c_str(), selected)) {
          m_selection = index;
          SetTemplate();
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    layout.addWidget();
    if (ImGui::Button(trNOOP("Add"))) {
      AddTemplate("New Template", Template::TemplateType::Command, "", {});
      m_selection = m_templates->templates.size() > 0 ? m_templates->templates.size() - 1 : 0;
      SetTemplate();
      SaveToFile();
    }
    layout.addWidget();
    ImGui::BeginDisabled(m_templates->templates.empty());
    if (ImGui::Button(trNOOP("Delete"))) {
      const int start = m_templates->templates.at(m_selection).id();
      if (m_templates->templates.size() == 1) {
        m_templates->templates.clear();
      } else {
        if (start >= 0) {
          m_templates->templates.erase(m_templates->templates.begin() + (start - 1));
        }
      }

      for (int idx{1}; auto& templ : m_templates->templates) {
        templ.setId(idx);
        idx++; // Reorder the indexes
      }
      m_selection = m_selection == m_templates->templates.size() ? (m_selection - 1) : m_selection;
      if (m_templates->templates.size() > 0) {
        SetTemplate();
      }
      SaveToFile();
    }
    ImGui::EndDisabled();
    layout.addWidget();
    ImGui::BeginDisabled(!(m_hasChanges || (m_currentTemplate && m_currentTemplate->hasChanges()) || m_templateType == 0) || m_templates->templates.empty());
    if (ImGui::Button(trNOOP("Apply"))) {
      SaveChanges();
      if (m_templates->serialize(Database::instance()->basePath / "data/Templates.json")) {
        ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Success, "Serialized data/Templates.json successfully!"});
      } else {
        ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Error, "Failed to serialize data/Templates.json!"});
      }
      m_hasChanges = false;
    }
    ImGui::EndDisabled();
  }

  if (!m_templates->templates.empty()) {
    {
      ImGui::HBoxLayout layout("##orpg_templates_properties", {ImGui::GetContentRegionAvail().x, 0});
      GroupBox nameGroup(trNOOP("Name"), "##orpg_templates_name_group", {layout.addWidget(1.f), 0});
      if (nameGroup.begin()) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##orpg_templates_name_input", &m_templateName)) {
          m_hasChanges = m_templateName != m_templates->templates.at(m_selection).name();
        }
      }
      nameGroup.end();
      layout.addWidget();
      GroupBox typeGroup(trNOOP("Type"), "##orpg_templates_type_group", {ImGui::GetDPIScaledValue(200.f), 0});
      if (typeGroup.begin()) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::BeginDisabled(m_templateType == 2); // Shouldn't let event templates change
        if (ImGui::BeginCombo("##orpg_templatetypes_list", DecodeEnumName(magic_enum::enum_name(static_cast<Template::TemplateType>(m_templateType))).c_str())) {
          int index{0};
          for (auto& dir : magic_enum::enum_values<Template::TemplateType>()) {

            if (dir == Template::TemplateType::Event) {
              continue;
            } // Skip event val

            bool is_selected = m_templateType == static_cast<int>(dir);
            if (ImGui::Selectable(DecodeEnumName(dir).c_str(), is_selected)) {
              m_templateType = static_cast<int>(dir);
              m_currentTemplate = CreateTemplateDialog(static_cast<Template::TemplateType>(m_templateType));
              if (m_templateType == static_cast<int>(m_templates->templates.at(m_selection).type())) {
                m_hasChanges = false;
              } else {
                m_hasChanges = true;
              }
            }
            if (is_selected)
              ImGui::SetItemDefaultFocus();
            index++;
          }
          ImGui::EndCombo();
        }
        ImGui::EndDisabled();
      }
      typeGroup.end();
    }

    GroupBox noteGroup(trNOOP("Note"), "##orpg_templates_note_group", {-FLT_MIN, 0});
    if (noteGroup.begin()) {
      ImGui::InputTextMultiline("##orpg_templates_note_input", &m_templateNote, {-FLT_MIN, ImGui::GetDPIScaledValue(150.f)});
    }
    noteGroup.end();

    GroupBox contentsGroup(trNOOP("Contents"), "##orpg_templates_contents_group", {-FLT_MIN, -FLT_MIN});
    if (contentsGroup.begin()) {
      if (m_templateType == 0) {
        m_commandEditor.draw();
      } else if (m_currentTemplate) {
        m_currentTemplate->draw();
      }
    }
    contentsGroup.end();
  }
  ImGui::EndChild();
}

void DBTemplatesTab::SetTemplate() {
  m_id = m_templates->templates.at(m_selection).id();
  m_templateName = m_templates->templates.at(m_selection).name();
  m_templateNote = m_templates->templates.at(m_selection).note();
  m_templateType = static_cast<int>(m_templates->templates.at(m_selection).type());
  m_currentTemplate = CreateTemplateDialog(static_cast<Template::TemplateType>(m_templateType));

  if (m_templates->templates.at(m_selection).commands() == "") {
    m_currentCommands.clear();
    m_currentCommands.emplace_back(std::make_shared<EventDummy>());
    m_currentCommands.back()->setIndent(0);
  } else {
    if (m_templateType == 0) {
      CommandParser parser;
      nlohmann::ordered_json cmdJson = nlohmann::ordered_json::parse(m_templates->templates.at(m_selection).commands());
      m_currentCommands = parser.parse(cmdJson);
    } else {
      m_currentCommands.clear(); // Everything else has no commands
    }
  }
  m_hasChanges = false;
}

void DBTemplatesTab::SaveChanges() {
  m_templates->templates.at(m_selection).setName(m_templateName);
  m_templates->templates.at(m_selection).setNote(m_templateNote);
  m_templates->templates.at(m_selection).setType(static_cast<Template::TemplateType>(m_templateType));
  if (m_templates->templates.at(m_selection).type() == Template::TemplateType::Command) {
    m_templates->templates.at(m_selection).setParameters({});
    nlohmann::ordered_json cmdJson;
    CommandParser::serialize(cmdJson, m_currentCommands);
    m_templates->templates.at(m_selection).setCommands(cmdJson.dump());
  } else if (m_templates->templates.at(m_selection).type() == Template::TemplateType::Tint && m_currentTemplate) {
    nlohmann::ordered_json cmdJson;
    CommandParser::serialize(cmdJson, m_currentCommands);
    m_templates->templates.at(m_selection).setCommands(cmdJson.dump());
    m_templates->templates.at(m_selection).setParameters(m_currentTemplate->getData());
  }
}
void DBTemplatesTab::AddTemplate(const std::string& label, const Template::TemplateType type, const std::string& commandString, const std::vector<int>& params) {

  m_currentCommands.clear();
  m_currentCommands.emplace_back(std::make_shared<EventDummy>());
  m_currentCommands.back()->setIndent(0);
  m_commandEditor.setCommands(&m_currentCommands);

  m_templates->addTemplate(Template(m_templates->templates.size() + 1, label + " " + std::to_string(m_templates->templates.size() + 1), "", type, commandString, params));

  m_id = m_templates->templates.back().id();
  m_templateName = m_templates->templates.back().name();
  m_templateType = static_cast<int>(m_templates->templates.back().type());

  nlohmann::ordered_json cmdJson;
  CommandParser::serialize(cmdJson, m_currentCommands);
  m_templates->templates.at(m_templates->templates.size() - 1).setCommands(cmdJson.dump());
}

void DBTemplatesTab::SaveToFile() const {
  if (m_templates->serialize(Database::instance()->basePath / "data/Templates.json")) {
    ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Success, "Serialized data/Templates.json successfully!"});
  } else {
    ImGui::InsertNotification(ImGuiToast{ImGuiToastType::Error, "Failed to serialize data/Templates.json!"});
  }
}