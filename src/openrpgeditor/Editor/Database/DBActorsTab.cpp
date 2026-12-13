#include "Editor/Database/DBActorsTab.hpp"
#include "Database/Class.hpp"
#include "Editor/Database/DBWidgets.hpp"

#include "Editor/Widgets/CharacterPicker.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/DatabaseEditor.hpp"
#include "Editor/Graphics/SideViewBattlerSheet.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiParsedText.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

void DBActorsTab::draw() {
  if (!isInitialized()) {
    return;
  }

  // The pickers and dialogs come first so what they change shows up in the same frame
  drawPickers();
  drawEquipmentDialog();

  if (ImGui::BeginChild("##orpg_actors_editor")) {
    m_actorList.drawColumn(
        m_actors->count(), m_selectedActor ? m_selectedActor->id() : 0,
        [this](const int id) {
          const auto* actor = m_actors->actor(id);
          return std::format("{}{}", Database::instance()->actorNameAndId(id), actor && actor->isModified() ? "*" : "");
        },
        [this](const int id) { selectActor(m_actors->actor(id)); },
        [this](const int maximum) {
          // Its records move when they're resized
          m_selectedActor = nullptr;
          m_actors->resize(maximum);
        });
    ImGui::SameLine();
    if (DBWidgets::BeginPropertiesPanel("##orpg_actors_editor_actors_actor_properties") && m_selectedActor) {
      if (ImGui::BeginChild("##orpg_actors_actor_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        drawImages();
        drawInitialEquipment();
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_actors_actors_panel_right")) {
        m_traitsEditor.draw({-FLT_MIN, DBWidgets::SpaceAboveNote()});
        DBWidgets::NoteGroup(*m_selectedActor);
      }
      ImGui::EndChild();
    }
    DBWidgets::EndPropertiesPanel();
  }
  ImGui::EndChild();
}

void DBActorsTab::selectActor(Actor* actor) {
  if (actor == m_selectedActor) {
    return;
  }
  m_selectedActor = actor;
  m_selectedEquip = 0;
  m_traitsEditor.setTraits(actor ? &actor->traits() : nullptr);
}

void DBActorsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_actors_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_actors_general_settings_form");
    form.addRow(trNOOP("Name"));
    DBWidgets::NameField(*m_selectedActor);
    form.addRow(trNOOP("Nickname"));
    if (std::string nickname = m_selectedActor->nickname(); ImGui::InputText("##orpg_actors_editor_actors_actor_nickname", &nickname)) {
      m_selectedActor->setNickname(nickname);
    }
    form.addRow(trNOOP("Class"));
    if (ImGui::BeginCombo("##orpg_actors_editor_class_combo", Database::instance()->classNameAndId(m_selectedActor->classId()).c_str())) {
      for (const auto& c : Database::instance()->classes->classes()) {
        if (c.id() == 0) {
          continue;
        }
        if (ImGui::Selectable(Database::instance()->classNameAndId(c.id()).c_str(), c.id() == m_selectedActor->classId())) {
          m_selectedActor->setClassId(c.id());
          m_selectedActor->setValid(true);
        }
      }
      ImGui::EndCombo();
    }
    form.addRow(trNOOP("Initial Level"));
    if (int initialLevel = m_selectedActor->initialLevel(); ImGui::SpinInt("##orpg_actors_initial_level_edit", &initialLevel)) {
      m_selectedActor->setInitialLevel(std::clamp(initialLevel, 1, 99));
    }
    form.addRow(trNOOP("Max Level"));
    if (int maxLevel = m_selectedActor->maxLevel(); ImGui::SpinInt("##orpg_actors_max_level_edit", &maxLevel)) {
      m_selectedActor->setMaxLevel(std::clamp(maxLevel, 1, 99));
    }
    form.addRow(trNOOP("Profile"));
    if (std::string profile = m_selectedActor->profile();
        ImGui::InputTextMultiline("##orpg_actors_profile", &profile, {-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2})) {
      m_selectedActor->setProfile(profile);
    }
  }
  group.end();
}

void DBActorsTab::drawImages() {
  // The buttons follow the actor, whether it was picked, another actor was selected, or a change was undone
  if (m_face.sheet() != m_selectedActor->faceName() || m_face.index() != m_selectedActor->faceIndex()) {
    m_face.set(m_selectedActor->faceName(), m_selectedActor->faceIndex());
  }
  if (m_character.sheet() != m_selectedActor->characterName() || m_character.index() != m_selectedActor->characterIndex()) {
    m_character.set(m_selectedActor->characterName(), m_selectedActor->characterIndex());
  }
  if (m_battler.image() != m_selectedActor->battlerName()) {
    m_battler.set(m_selectedActor->battlerName());
  }

  // The three images share the row, shrinking to fit when it's narrower than they are. Double clicking an image opens its
  // picker.
  const auto imageGroup = [](const char* title, const char* id, const float width, auto& button) {
    GroupBox group(title, std::format("{}_group", id), {width, 0});
    if (group.begin()) {
      const float imageSize = ImGui::GetScaledValue(144.f);
      const float fit = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x * 2;
      button.draw(id, ImVec2{imageSize, imageSize}, width > 0.f ? std::clamp(fit / imageSize, 0.1f, 1.f) : 1.f);
    }
    group.end();
  };

  GroupBox group(trNOOP("Images"), "##orpg_actors_images", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::HBoxLayout layout("##orpg_actors_images_layout", {ImGui::GetContentRegionAvail().x, 0});
    imageGroup(trNOOP("Face"), "##orpg_actors_face_image", layout.addWidget(1.f), m_face);
    imageGroup(trNOOP("Character"), "##orpg_actors_character_image", layout.addWidget(1.f), m_character);
    imageGroup(trNOOP("[SV] Battler"), "##orpg_actors_battler_image", layout.addWidget(1.f), m_battler);
  }
  group.end();
}

void DBActorsTab::drawInitialEquipment() {
  // Fills the rest of the column, but keeps a few rows visible when the column is short
  const float height = std::max(ImGui::GetContentRegionAvail().y, ImGui::GetScaledValue(150.f));
  GroupBox group(trNOOP("Initial Equipment"), "##orpg_actors_initial_equipment", {-FLT_MIN, height});
  if (group.begin() &&
      ImGui::BeginTable("##orpg_actors_actor_init_equip", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, {-FLT_MIN, -FLT_MIN})) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(trNOOP("Type"));
    ImGui::TableSetupColumn(trNOOP("Equipment Item"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();
    const auto& equipTypes = Database::instance()->system->equipTypes();

    for (int i = 0; i < static_cast<int>(equipTypes.size()) - 1; i++) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      const int etypeId = Database::instance()->slotIdToEquipId(m_selectedActor->id(), i);
      int dataId = i < m_selectedActor->equips().size() ? m_selectedActor->equips()[i] : 0;
      if (!Database::instance()->checkEquipable(m_selectedActor->id(), etypeId, dataId)) {
        dataId = 0;
      }

      if (ImGui::Selectable(std::format("{}##{}", equipTypes[etypeId], i).c_str(), m_selectedEquip == i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
        m_selectedEquip = i;
        if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
          m_showEquipEdit = true;
          m_chosenDataId = dataId;
          m_chosenEquipId = etypeId;
        }
      }

      ImGui::TableNextColumn();
      ImGui::TextUnformatted(Database::instance()->itemDisplayName(etypeId <= 1, dataId).c_str());
    }
    ImGui::EndTable();
  }
  group.end();
}

void DBActorsTab::drawEquipmentDialog() {
  if (!m_showEquipEdit || !m_selectedActor) {
    return;
  }

  if (m_equipDialog.begin(trNOOP("Select Equipment"), m_showEquipEdit)) {
    std::vector<int> equipList;
    if (!Database::instance()->isEquipTypeSealed(m_selectedActor->id(), m_chosenEquipId)) {
      if (m_chosenEquipId <= 1) {
        for (int i = 0; const auto& wp : Database::instance()->weapons->weapons()) {
          if (Database::instance()->isEquipWeaponTypeOk(m_selectedActor->id(), wp.wtypeId())) {
            equipList.push_back(i);
          }
          ++i;
        }
      } else {
        for (int i = 0; const auto& ar : Database::instance()->armors->armors()) {
          if (m_chosenEquipId == ar.etypeId() && Database::instance()->isEquipArmorTypeOk(m_selectedActor->id(), ar.atypeId())) {
            equipList.push_back(i);
          }
          ++i;
        }
      }
    }

    GroupBox group(m_chosenEquipId <= 1 ? trNOOP("Weapon") : trNOOP("Armor"), "##orpg_actors_equipment_group", {-FLT_MIN, 0});
    if (group.begin()) {
      const auto preview = m_chosenDataId == 0 ? std::string{trNOOP("None")} : Database::instance()->itemDisplayName(m_chosenEquipId <= 1, m_chosenDataId);
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::BeginCombo("##equip_combo", preview.c_str())) {
        if (ImGui::Selectable(std::format("{}##_{}", trNOOP("None"), 0).c_str(), m_chosenDataId == 0)) {
          m_chosenDataId = 0;
        }
        for (const auto& equip : equipList) {
          if (ImGui::Selectable(std::format("{}##_{}", Database::instance()->itemDisplayName(m_chosenEquipId <= 1, equip), equip).c_str(), m_chosenDataId == equip)) {
            m_chosenDataId = equip;
          }
        }
        ImGui::EndCombo();
      }
    }
    group.end();

    if (const auto button = m_equipDialog.end(); button == ModalDialog::Button::Ok) {
      m_selectedActor->setEquip(m_selectedEquip, m_chosenDataId);
      m_showEquipEdit = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_showEquipEdit = false;
    }
  }
}

void DBActorsTab::drawPickers() {
  if (!m_selectedActor) {
    return;
  }
  if (m_character.drawPicker()) {
    m_selectedActor->setCharacterName(m_character.sheet());
    m_selectedActor->setCharacterIndex(m_character.index());
  }
  if (m_battler.drawPicker()) {
    m_selectedActor->setBattlerName(m_battler.image());
  }
  if (m_face.drawPicker()) {
    m_selectedActor->setFaceName(m_face.sheet());
    m_selectedActor->setFaceIndex(m_face.index());
  }
}

std::optional<UndoRecord> DBActorsTab::undoRecord() const {
  if (!m_selectedActor) {
    return std::nullopt;
  }
  const int id = m_selectedActor->id();
  return UndoRecord::make<Actor>(std::format("actor:{}", id), trFormat("Actor {:04}", id), [id] { return Database::instance()->actors->actor(id); });
}
