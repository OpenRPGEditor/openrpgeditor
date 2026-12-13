#include "Editor/Database/DBTroopsTab.hpp"
#include "Database/Troops.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "orei18n.hpp"
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <format>

void DBTroopsTab::selectTroop(Troop* troop) {
  m_selectedTroop = troop;
  m_troopsEditor.setTroop(troop);
  m_preview.setSelectedMember(-1);
}

void DBTroopsTab::draw() {
  if (!m_troops) {
    return;
  }
  // A troop whose record moved, as when the list was resized or a change was undone, is found again by its ID
  if (m_selectedTroop && m_troops->troop(m_selectedTroop->id()) != m_selectedTroop) {
    selectTroop(m_troops->troop(m_selectedTroop->id()));
  }
  if (!m_selectedTroop && m_troops->count() > 0) {
    selectTroop(m_troops->troop(1));
  }

  // The picker comes first so what it changes shows up in the same frame
  drawBattlebackPicker();

  if (ImGui::BeginChild("#orpg_troops_editor")) {
    m_troopList.drawColumn(
        m_troops->count(), m_selectedTroop ? m_selectedTroop->id() : 0, [](const int id) { return Database::instance()->troopNameAndId(id); },
        [this](const int id) { selectTroop(m_troops->troop(id)); },
        [this](const int maximum) {
          // Its records move when they're resized
          selectTroop(nullptr);
          m_troops->resize(maximum);
        });
    ImGui::SameLine();
    if (DBWidgets::BeginPropertiesPanel("##orpg_troops_editor_troops_troop_properties") && m_selectedTroop) {
      drawGeneralSettings();
      GroupBox eventGroup(trNOOP("Battle Event"), "##orpg_troops_battle_event", {-FLT_MIN, -FLT_MIN});
      if (eventGroup.begin()) {
        m_troopsEditor.draw();
      }
      eventGroup.end();
    }
    DBWidgets::EndPropertiesPanel();
  }
  ImGui::EndChild();
}

void DBTroopsTab::drawBattlebackPicker() {
  // The battle's shown over the system's battlebacks until others are chosen
  if (m_preview.battleback1().empty() && m_preview.battleback2().empty() && Database::instance()->system) {
    m_preview.setBattlebacks(Database::instance()->system->battleback1Name(), Database::instance()->system->battleback2Name());
  }
  if (!m_battlebackPicker) {
    return;
  }
  if (const auto [closed, confirmed] = m_battlebackPicker->draw(); closed) {
    if (confirmed) {
      m_battlebackPicker->accept();
      m_preview.setBattlebacks(m_battlebackPicker->selectedImage(), m_battlebackPicker->selectedImage2());
    }
    m_battlebackPicker.reset();
  }
}

void DBTroopsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_troops_general_settings", {-FLT_MIN, 0});
  if (!group.begin()) {
    group.end();
    return;
  }

  {
    // The name, with the buttons that work on the whole troop next to it
    ImGui::HBoxLayout layout("##orpg_troops_name_layout", {ImGui::GetContentRegionAvail().x, 0});
    layout.addWidget();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(trNOOP("Name"));
    ImGui::SetNextItemWidth(layout.addWidget(1.f));
    DBWidgets::NameField(*m_selectedTroop);
    layout.addWidget();
    if (ImGui::Button(trNOOP("Auto-name"))) {
      std::vector<int> ids;
      for (const auto& member : m_selectedTroop->members()) {
        ids.push_back(member.enemyId());
      }
      m_selectedTroop->setName(TroopLayout::autoName(ids, [this](const int id) {
        const Enemy* enemy = m_enemies->enemy(id);
        return enemy ? enemy->name() : std::string{};
      }));
    }
    layout.addWidget();
    if (ImGui::Button(trNOOP("Change BG..."))) {
      m_battlebackPicker.emplace(ImagePicker::PickerMode::Battleback, m_preview.battleback1(), m_preview.battleback2());
      m_battlebackPicker->setOpen(true);
    }
    layout.addWidget();
    // TODO: Needs the game's runtime to run a battle
    ImGui::BeginDisabled();
    ImGui::Button(trNOOP("Battle Test..."));
    ImGui::EndDisabled();
  }

  drawMembers();
  group.end();
}

void DBTroopsTab::drawMembers() {
  auto& members = m_selectedTroop->members();
  const float height = ImGui::GetScaledValue(240.f);
  // The battle preview, the buttons that move enemies in and out of it and the enemies to pick from
  ImGui::HBoxLayout layout("##orpg_troops_members_layout", {ImGui::GetContentRegionAvail().x, 0});
  layout.addWidget();
  m_preview.draw(*m_selectedTroop, {height * TroopLayout::ScreenWidth / TroopLayout::ScreenHeight, height});
  layout.addWidget();
  {
    ImGui::VBoxLayout buttons("##orpg_troops_member_buttons", {0, height});
    buttons.addStretch();
    const float width = std::max({ImGui::CalcTextSize(trNOOP("< Add")).x, ImGui::CalcTextSize(trNOOP("Remove >")).x, ImGui::CalcTextSize(trNOOP("Clear")).x, ImGui::CalcTextSize(trNOOP("Align")).x}) +
                        ImGui::GetStyle().FramePadding.x * 2;
    buttons.addWidget();
    ImGui::BeginDisabled(!m_selectedEnemy || members.size() >= TroopLayout::MaxMembers);
    if (ImGui::Button(trNOOP("< Add"), {width, 0})) {
      addMember(m_selectedEnemy->id());
    }
    ImGui::EndDisabled();
    buttons.addWidget();
    ImGui::BeginDisabled(m_preview.selectedMember() < 0);
    if (ImGui::Button(trNOOP("Remove >"), {width, 0})) {
      auto copy = members;
      copy.erase(copy.begin() + m_preview.selectedMember());
      m_selectedTroop->setMembers(copy);
      m_preview.setSelectedMember(-1);
    }
    ImGui::EndDisabled();
    buttons.addWidget();
    ImGui::BeginDisabled(members.empty());
    if (ImGui::Button(trNOOP("Clear"), {width, 0})) {
      m_selectedTroop->setMembers({});
      m_preview.setSelectedMember(-1);
    }
    buttons.addWidget();
    if (ImGui::Button(trNOOP("Align"), {width, 0})) {
      alignMembers();
    }
    ImGui::EndDisabled();
    buttons.addStretch();
  }
  const float listWidth = layout.addWidget(1.f);
  if (ImGui::BeginChild("##orpg_troops_enemies_list", {listWidth > 0 ? listWidth : ImGui::GetScaledValue(200.f), height}, ImGuiChildFlags_FrameStyle)) {
    for (auto& enemy : m_enemies->enemies()) {
      if (enemy.id() == 0) {
        continue;
      }
      ImGui::PushID(enemy.id());
      if (ImGui::Selectable(Database::instance()->enemyNameAndId(enemy.id()).c_str(), &enemy == m_selectedEnemy, ImGuiSelectableFlags_AllowDoubleClick) ||
          (ImGui::IsItemFocused() && m_selectedEnemy != &enemy)) {
        m_selectedEnemy = &enemy;
        // Double clicking an enemy adds it, as "< Add" does
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && members.size() < TroopLayout::MaxMembers) {
          addMember(enemy.id());
        }
      }
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
}

void DBTroopsTab::addMember(const int enemyId) {
  auto copy = m_selectedTroop->members();
  Troop::Member member;
  member.setEnemyId(enemyId);
  copy.push_back(member);
  m_selectedTroop->setMembers(copy);
  // Lined up with the others, as the MV editor adds them
  alignMembers();
  m_preview.setSelectedMember(static_cast<int>(copy.size()) - 1);
}

void DBTroopsTab::alignMembers() {
  auto& members = m_selectedTroop->members();
  std::vector<int> widths;
  for (const auto& member : members) {
    widths.push_back(static_cast<int>(TroopPreview::enemySize(member.enemyId()).x));
  }
  const std::vector<int> xs = TroopLayout::alignedX(widths);
  for (std::size_t i = 0; i < members.size(); ++i) {
    members[i].setX(xs[i]);
    members[i].setY(TroopLayout::Baseline);
  }
}

std::optional<UndoRecord> DBTroopsTab::undoRecord() const {
  if (!m_selectedTroop) {
    return std::nullopt;
  }
  const int id = m_selectedTroop->id();
  return UndoRecord::make<Troop>(std::format("troop:{}", id), trFormat("Troop {:04}", id), [id] { return Database::instance()->troops->troop(id); });
}
