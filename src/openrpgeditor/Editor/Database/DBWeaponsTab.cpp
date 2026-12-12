#include "Editor/Database/DBWeaponsTab.hpp"
#include "Database/Weapons.hpp"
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

void DBWeaponsTab::draw() {
  if (!m_weapons) {
    return;
  }

  // The picker comes first so what it changes shows up in the same frame
  if (m_animationPicker) {
    if (const auto [closed, confirmed] = m_animationPicker->draw(); closed) {
      if (confirmed && m_selectedWeapon) {
        m_selectedWeapon->setAnimationId(m_animationPicker->selection());
      }
      m_animationPicker.reset();
    }
  }

  if (ImGui::BeginChild("#orpg_weapons_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_weapons_editor_weapons", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_weapons->count());
      const auto [selected, maximum] = m_weaponList.draw(ids, m_weapons->count(), m_selectedWeapon ? m_selectedWeapon->id() : 0, [this](const int id) {
        const auto* weapon = m_weapons->weapon(id);
        return std::format("{:04} {}", id, weapon ? weapon->name() : "");
      });
      if (selected) {
        selectWeapon(m_weapons->weapon(*selected));
      }
      if (maximum) {
        const int id = m_selectedWeapon ? m_selectedWeapon->id() : 1;
        m_weapons->resize(*maximum);
        // The selected weapon may have been removed, the last one takes its place
        m_selectedWeapon = nullptr;
        selectWeapon(m_weapons->weapon(std::min(id, m_weapons->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_weapons_editor_weapons_weapon_properties") && m_selectedWeapon) {
      if (ImGui::BeginChild("##orpg_weapons_weapon_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        DBWidgets::ParameterChangesGroup(*m_selectedWeapon);
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_weapons_weapon_panel_right")) {
        // The note gets a third of the column, the traits the rest
        const float noteHeight = std::max(ImGui::GetDPIScaledValue(150.f), ImGui::GetContentRegionAvail().y / 3);
        m_traitsEditor.draw({-FLT_MIN, ImGui::GetContentRegionAvail().y - noteHeight - ImGui::GetStyle().ItemSpacing.y});
        GroupBox noteGroup(trNOOP("Note"), "##orpg_weapons_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedWeapon->note(); ImGui::InputTextMultiline(std::format("##orpg_database_weapon_note{}", m_selectedWeapon->id()).c_str(), &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedWeapon->setNote(note);
          }
        }
        noteGroup.end();
      }
      ImGui::EndChild();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBWeaponsTab::selectWeapon(Weapon* weapon) {
  if (weapon == m_selectedWeapon) {
    return;
  }
  m_selectedWeapon = weapon;
  m_traitsEditor.setTraits(weapon ? &weapon->traits() : nullptr);
  // The icon is composited again for the new weapon
  m_itemButtonTexture.reset();
}

void DBWeaponsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_weapons_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_weapons_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedWeapon->name(); ImGui::InputText("##orpg_weapons_editor_name", &name)) {
      m_selectedWeapon->setName(name);
    }
    form.addRow(trNOOP("Icon"));
    DBWidgets::IconField("##orpg_database_weapons_image", m_itemButtonTexture, m_itemSheet, m_selectedWeapon->iconIndex(), 38);
    form.addRow(trNOOP("Description"));
    if (std::string description = m_selectedWeapon->description();
        ImGui::InputTextMultiline("##orpg_database_weapons_description", &description, {-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2})) {
      m_selectedWeapon->setDescription(description);
    }
    form.addRow(trNOOP("Weapon Type"));
    if (int wtypeId = m_selectedWeapon->wtypeId(); DBWidgets::TypeCombo("##orpg_database_weapons_wtype", Database::instance()->system->weaponTypes(), wtypeId)) {
      m_selectedWeapon->setWtypeId(wtypeId);
    }
    form.addRow(trNOOP("Price"));
    if (int price = m_selectedWeapon->price(); ImGui::SpinInt("##orpg_database_weapons_price", &price)) {
      m_selectedWeapon->setPrice(std::clamp(price, 0, 999999));
    }
    form.addRow(trNOOP("Animation"));
    const int animationId = m_selectedWeapon->animationId();
    const std::string animation = animationId == -1 ? trNOOP("Normal Attack") : animationId == 0 ? trNOOP("None") : Database::instance()->animationName(animationId);
    if (ImGui::Button(std::format("{}##orpg_database_weapon_animation", animation).c_str(), {-FLT_MIN, 0})) {
      m_animationPicker = AnimationPicker(Database::instance()->animations->animations(), animationId);
      m_animationPicker->setOpen(true);
    }
  }
  group.end();
}

std::optional<UndoRecord> DBWeaponsTab::undoRecord() const {
  if (!m_selectedWeapon) {
    return std::nullopt;
  }
  const int id = m_selectedWeapon->id();
  return UndoRecord::make<Weapon>(std::format("weapon:{}", id), trFormat("Weapon {:04}", id), [id] { return Database::instance()->weapons->weapon(id); });
}
