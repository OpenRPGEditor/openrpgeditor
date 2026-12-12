#include "Editor/Events/Commands/Dialog_ChangeEquipment.hpp"

#include "Database/Database.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeEquipment::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_equipment_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    if (m_actorBox.draw()) {
      makeEquipTypeList();
    }
  }
  actorGroupBox.end();
  GroupBox equipTypeGroupBox(trNOOP("Equipment Type"), "##change_equipment_equip_type_group", {-1, 0});
  if (equipTypeGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##equip_type_list", m_equipmentTypes[m_equipmentType].c_str())) {
      for (int i = 0; const auto& name : m_equipmentTypes) {
        if (ImGui::Selectable(name.c_str(), i == m_equipmentType)) {
          m_equipmentType = i;
          makeEquipableItemList();
        }
        ++i;
      }
      ImGui::EndCombo();
    }
  }
  equipTypeGroupBox.end();
  GroupBox equipGroupBox(trNOOP("Equipment Item"), "##change_equipment_equip_item_group", {-1, 0});
  if (equipGroupBox.begin()) {
    ImGui::SetNextItemWidth(-1);
    const int etypeId = Database::instance()->slotIdToEquipId(m_actorBox.id(), m_equipmentType);
    if (ImGui::BeginCombo("##equip_item_list", Database::instance()->itemDisplayName(etypeId <= 1, m_equipmentItem).c_str())) {
      for (const auto item : m_equipableItems) {
        if (ImGui::Selectable(Database::instance()->itemDisplayName(etypeId <= 1, item).c_str(), item == m_equipmentItem)) {
          m_equipmentItem = item;
        }
      }
      ImGui::EndCombo();
    }
  }
  equipGroupBox.end();
}

void Dialog_ChangeEquipment::save() {
  m_command->actorId = m_actorBox.id();
  m_command->equipType = m_equipmentType;
  m_command->equipment = m_equipmentItem;
}

void Dialog_ChangeEquipment::makeEquipableItemList() {
  m_equipableItems.clear();
  m_equipableItems.emplace_back(0);

  const int etypeId = Database::instance()->slotIdToEquipId(m_actorBox.id(), m_equipmentType);
  if (Database::instance()->isEquipTypeSealed(m_actorBox.id(), etypeId)) {
    return;
  }
  if (etypeId <= 1) {
    for (int i = 1; i < Database::instance()->weapons->weapons().size(); i++) {
      if (Database::instance()->isEquipWeaponTypeOk(m_actorBox.id(), Database::instance()->weapons->weapon(i)->wtypeId())) {
        m_equipableItems.emplace_back(i);
      }
    }
    return;
  }
  for (int i = 1; i < Database::instance()->armors->armors().size(); i++) {
    if (const auto& armor = Database::instance()->armors->armor(i); armor->etypeId() == etypeId && Database::instance()->isEquipArmorTypeOk(m_actorBox.id(), armor->atypeId())) {
      m_equipableItems.emplace_back(i);
    }
  }
}

void Dialog_ChangeEquipment::makeEquipTypeList() {
  m_equipmentTypes.clear();
  if (!Database::instance()->actors->actor(m_actorBox.id())) {
    m_equipableItems.clear();
    m_equipableItems.emplace_back(0);
    return;
  }

  for (int i = 0; i < Database::instance()->system->equipTypes().size() - 1; ++i) {
    const std::string name = Database::instance()->instance()->equipTypeName(Database::instance()->slotIdToEquipId(m_actorBox.id(), i));
    m_equipmentTypes.emplace_back(name);
  }
  makeEquipableItemList();
}
