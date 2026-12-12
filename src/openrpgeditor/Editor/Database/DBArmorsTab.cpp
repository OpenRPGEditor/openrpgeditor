#include "Editor/Database/DBArmorsTab.hpp"
#include "Database/Armors.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

void DBArmorsTab::draw() {
  if (!m_armors) {
    return;
  }

  if (ImGui::BeginChild("#orpg_armors_editor")) {
    m_armorList.drawColumn(
        m_armors->count(), m_selectedArmor ? m_selectedArmor->id() : 0,
        [this](const int id) {
          const auto* armor = m_armors->armor(id);
          return std::format("{:04} {}", id, armor ? armor->name() : "");
        },
        [this](const int id) { selectArmor(m_armors->armor(id)); },
        [this](const int maximum) {
          // Its records move when they're resized
          m_selectedArmor = nullptr;
          m_armors->resize(maximum);
        });
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_armors_editor_armors_armor_properties") && m_selectedArmor) {
      if (ImGui::BeginChild("##orpg_armors_armor_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        DBWidgets::ParameterChangesGroup(*m_selectedArmor);
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_armors_armor_panel_right")) {
        m_traitsEditor.draw({-FLT_MIN, DBWidgets::SpaceAboveNote()});
        DBWidgets::NoteGroup(*m_selectedArmor);
      }
      ImGui::EndChild();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBArmorsTab::selectArmor(Armor* armor) {
  if (armor == m_selectedArmor) {
    return;
  }
  m_selectedArmor = armor;
  m_traitsEditor.setTraits(armor ? &armor->traits() : nullptr);
  // The icon is composited again for the new armor
  m_itemButtonTexture.reset();
}

void DBArmorsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_armors_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_armors_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedArmor->name(); ImGui::InputText("##orpg_armors_editor_name", &name)) {
      m_selectedArmor->setName(name);
    }
    form.addRow(trNOOP("Icon"));
    DBWidgets::IconField("##orpg_database_armors_image", m_itemButtonTexture, m_itemSheet, m_selectedArmor->iconIndex(), 38);
    form.addRow(trNOOP("Description"));
    if (std::string description = m_selectedArmor->description();
        ImGui::InputTextMultiline("##orpg_database_armors_description", &description, {-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2})) {
      m_selectedArmor->setDescription(description);
    }
    form.addRow(trNOOP("Armor Type"));
    if (int atypeId = m_selectedArmor->atypeId(); DBWidgets::TypeCombo("##orpg_database_armors_atype", Database::instance()->system->armorTypes(), atypeId)) {
      m_selectedArmor->setAtypeId(atypeId);
    }
    form.addRow(trNOOP("Equipment Type"));
    if (ImGui::BeginCombo("##orpg_database_armors_etype", Database::instance()->system->equipType(m_selectedArmor->etypeId()).c_str())) {
      const auto& equipTypes = Database::instance()->system->equipTypes();
      for (int index = 1; index < static_cast<int>(equipTypes.size()); ++index) {
        const std::string name = equipTypes[index].empty() ? std::format("#{:02}", index) : equipTypes[index];
        if (ImGui::Selectable(std::format("{}##_{}", name, index).c_str(), index == m_selectedArmor->etypeId())) {
          m_selectedArmor->setEtypeId(index);
        }
      }
      ImGui::EndCombo();
    }
    form.addRow(trNOOP("Price"));
    if (int price = m_selectedArmor->price(); ImGui::SpinInt("##orpg_database_armors_price", &price)) {
      m_selectedArmor->setPrice(std::clamp(price, 0, 999999));
    }
  }
  group.end();
}

std::optional<UndoRecord> DBArmorsTab::undoRecord() const {
  if (!m_selectedArmor) {
    return std::nullopt;
  }
  const int id = m_selectedArmor->id();
  return UndoRecord::make<Armor>(std::format("armor:{}", id), trFormat("Armor {:04}", id), [id] { return Database::instance()->armors->armor(id); });
}
