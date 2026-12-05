#include "Editor/EventCommands/Dialog_ChangeEquipment.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_ChangeEquipment::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_equipment_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    ImGui::PushID("##change_equip_actor_selection");
    if (ImGui::EllipsesButton(Database::instance()->actorNameAndId(m_actor).c_str(), ImVec2{-1, 0})) {
      m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
      m_actorPicker->setOpen(true);
    }
    ImGui::PopID();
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
    const int etypeId = Database::instance()->slotIdToEquipId(m_actor, m_equipmentType);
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
  m_command->actorId = m_actor;
  m_command->equipType = m_equipmentType;
  m_command->equipment = m_equipmentItem;
}

void Dialog_ChangeEquipment::makeEquipableItemList() {
  m_equipableItems.clear();
  m_equipableItems.emplace_back(0);

  const int etypeId = Database::instance()->slotIdToEquipId(m_actor, m_equipmentType);
  if (Database::instance()->isEquipTypeSealed(m_actor, etypeId)) {
    return;
  }
  if (etypeId <= 1) {
    for (int i = 1; i < Database::instance()->weapons->weapons().size(); i++) {
      if (Database::instance()->isEquipWeaponTypeOk(m_actor, Database::instance()->weapons->weapon(i)->wtypeId())) {
        m_equipableItems.emplace_back(i);
      }
    }
    return;
  }
  for (int i = 1; i < Database::instance()->armors->armors().size(); i++) {
    if (const auto& armor = Database::instance()->armors->armor(i); armor->etypeId() == etypeId && Database::instance()->isEquipArmorTypeOk(m_actor, armor->atypeId())) {
      m_equipableItems.emplace_back(i);
    }
  }
}

void Dialog_ChangeEquipment::makeEquipTypeList() {
  m_equipmentTypes.clear();
  if (!Database::instance()->actors->actor(m_actor)) {
    m_equipableItems.clear();
    m_equipableItems.emplace_back(0);
    return;
  }

  for (int i = 0; i < Database::instance()->system->equipTypes().size() - 1; ++i) {
    const std::string name = Database::instance()->instance()->equipTypeName(Database::instance()->slotIdToEquipId(m_actor, i));
    m_equipmentTypes.emplace_back(name);
  }
  makeEquipableItemList();
}

void Dialog_ChangeEquipment::drawPickers() {
  if (!m_actorPicker) {
    return;
  }
  if (const auto [closed, confirmed] = m_actorPicker->draw(); closed) {
    if (confirmed) {
      m_actor = m_actorPicker->selection();
      makeEquipTypeList();
    }
    m_actorPicker.reset();
  }
}