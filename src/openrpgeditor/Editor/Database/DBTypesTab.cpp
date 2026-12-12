#include "Editor/Database/DBTypesTab.hpp"

#include "Database/System.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

void DBTypesTab::setInitialBuffer(const std::vector<std::string>& list, std::string& buffer, const int selected) {
  if (list.empty()) {
    buffer.clear();
  }

  if (buffer.empty() && selected > 0 && selected < list.size()) {
    buffer = list[selected];
  }
}

void DBTypesTab::drawTypeTable(const std::string_view id, const std::string_view listId, const std::string_view label, const std::vector<std::string>& list, int& selected, const EditType editType,
                               std::string& buffer) {
  ImGui::PushFont(App::APP->getMonoFont());
  auto calc = ImGui::CalcTextSize("ABCDEFGKLMNOPQRSTUVWXYZABCDEFG");
  calc.y *= 16;
  calc.y += ImGui::GetStyle().ItemSpacing.y * 32;
  ImGui::PopFont();

  // As wide as the list, so the name field and button below it, which fill the group, don't widen it
  GroupBox group(label, id, {calc.x + ImGui::GetStyle().FramePadding.x * 2, 0});
  if (group.begin()) {
    ImGui::PushFont(App::APP->getMonoFont());
    if (ImGui::BeginTable(listId.data(), 1, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, calc)) {
      for (int i = 1; i < list.size(); ++i) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(std::format("{:02} {}##_{}", i, list[i], listId).c_str(), i == selected, ImGuiSelectableFlags_SpanAllColumns)) {
          buffer = list[i];
          selected = i;
        }
      }
      if (ImGui::IsKeyPressed(ImGuiKey_Delete) && ImGui::IsWindowFocused() && selected > 0 && selected < list.size()) {
        if (editType == EditType::Element) {
          m_system->setElement(selected, "");
        }
        if (editType == EditType::Skill) {
          m_system->setSkillType(selected, "");
        }
        if (editType == EditType::Weapon) {
          m_system->setWeaponType(selected, "");
        }
        if (editType == EditType::Armor) {
          m_system->setArmorType(selected, "");
        }
        if (editType == EditType::Equipment) {
          m_system->setEquipType(selected, "");
        }
      }
      ImGui::EndTable();
    }
    ImGui::PopFont();

    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText(std::format("{}_edit", listId).c_str(), &buffer) && selected > 0 && selected < list.size()) {

      if (editType == EditType::Element) {
        m_system->setElement(selected, buffer);
      }
      if (editType == EditType::Skill) {
        m_system->setSkillType(selected, buffer);
      }
      if (editType == EditType::Weapon) {
        m_system->setWeaponType(selected, buffer);
      }
      if (editType == EditType::Armor) {
        m_system->setArmorType(selected, buffer);
      }
      if (editType == EditType::Equipment) {
        m_system->setEquipType(selected, buffer);
      }
    }

    if (ImGui::Button(trNOOP("Change Maximum..."), {-FLT_MIN, 0})) {
      m_editMax = static_cast<int>(list.size()) - 1;
      m_maxEditType = editType;
      m_maximumDialogOpen = true;
    }
  }
  group.end();
}
void DBTypesTab::draw() {
  setInitialBuffer(m_system->elements(), m_elementBuffer, m_selectedElement);
  setInitialBuffer(m_system->skillTypes(), m_skillBuffer, m_selectedSkill);
  setInitialBuffer(m_system->weaponTypes(), m_weaponBuffer, m_selectedWeapon);
  setInitialBuffer(m_system->armorTypes(), m_armorBuffer, m_selectedArmor);
  setInitialBuffer(m_system->equipTypes(), m_equipmentBuffer, m_selectedEquipment);

  drawChangeMaximumDialog();

  if (ImGui::BeginChild("##orpg_types_editor", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
    drawTypeTable("##orpg_types_elements"sv, "##types_elements_list"sv, trNOOP("Elements"), m_system->elements(), m_selectedElement, EditType::Element, m_elementBuffer);
    ImGui::SameLine();
    drawTypeTable("##orpg_types_skills"sv, "##types_skills_list"sv, trNOOP("Skill Types"), m_system->skillTypes(), m_selectedSkill, EditType::Skill, m_skillBuffer);
    ImGui::SameLine();
    drawTypeTable("##orpg_types_weapons"sv, "##types_weapons_list"sv, trNOOP("Weapon Types"), m_system->weaponTypes(), m_selectedWeapon, EditType::Weapon, m_weaponBuffer);
    ImGui::SameLine();
    drawTypeTable("##orpg_types_armors"sv, "##types_armors_list"sv, trNOOP("Armor Types"), m_system->armorTypes(), m_selectedArmor, EditType::Armor, m_armorBuffer);
    ImGui::SameLine();
    drawTypeTable("##orpg_types_equips"sv, "##types_equips_list"sv, trNOOP("Equipment Types"), m_system->equipTypes(), m_selectedEquipment, EditType::Equipment, m_equipmentBuffer);
  }
  ImGui::EndChild();
}

void DBTypesTab::drawChangeMaximumDialog() {
  if (!m_maximumDialogOpen) {
    return;
  }

  if (m_maximumDialog.begin(trNOOP("Change Maximum"), m_maximumDialogOpen)) {
    GroupBox group(trNOOP("Maximum"), "##types_change_maximum_group", {-FLT_MIN, 0});
    if (group.begin()) {
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::SpinInt("##types_change_maximum_value", &m_editMax)) {
        // The equipment types need at least the weapon slot
        m_editMax = std::clamp(m_editMax, m_maxEditType == EditType::Equipment ? 1 : 0, 99);
      }
      ImGui::TextDisabled("%s", trNOOP("Types past the new maximum are removed."));
    }
    group.end();

    if (const auto button = m_maximumDialog.end(); button == ModalDialog::Button::Ok) {
      // Index 0 of each list is unused, so a maximum of N is N + 1 entries
      const int size = m_editMax + 1;
      switch (m_maxEditType) {
      case EditType::Element:
        m_system->resizeElements(size);
        m_selectedElement = std::min(m_selectedElement, m_editMax);
        break;
      case EditType::Skill:
        m_system->resizeSkillTypes(size);
        m_selectedSkill = std::min(m_selectedSkill, m_editMax);
        break;
      case EditType::Weapon:
        m_system->resizeWeaponTypes(size);
        m_selectedWeapon = std::min(m_selectedWeapon, m_editMax);
        break;
      case EditType::Armor:
        m_system->resizeArmorTypes(size);
        m_selectedArmor = std::min(m_selectedArmor, m_editMax);
        break;
      case EditType::Equipment:
        m_system->resizeEquipTypes(size);
        m_selectedEquipment = std::min(m_selectedEquipment, m_editMax);
        break;
      }
      m_maximumDialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_maximumDialogOpen = false;
    }
  }
}

std::optional<UndoRecord> DBTypesTab::undoRecord() const {
  // Every tab that edits System shares its record, so switching between them doesn't start a new step
  return UndoRecord::make<System>("system", tr("Types"), [] { return &Database::instance()->system.value(); });
}
