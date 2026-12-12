#include "Editor/Database/DBTroopsTab.hpp"
#include "Database/Troops.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

void DBTroopsTab::draw() {
  if (!m_troops) {
    return;
  }

  if (ImGui::BeginChild("#orpg_troops_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_troops_editor_troops", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_troops->count());
      const auto [selected, maximum] = m_troopList.draw(ids, m_troops->count(), m_selectedTroop ? m_selectedTroop->id() : 0, [](const int id) { return Database::instance()->troopNameAndId(id); });
      if (selected) {
        m_selectedTroop = m_troops->troop(*selected);
        /* FIXME: Currently causes a crash */
        // m_troopsEditor.setTroop(m_selectedTroop);
      }
      if (maximum) {
        const int id = m_selectedTroop ? m_selectedTroop->id() : 1;
        m_troops->resize(*maximum);
        // The selected troop may have been removed, the last one takes its place
        m_selectedTroop = m_troops->troop(std::min(id, m_troops->count()));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_troops_editor_troops_troop_properties") && m_selectedTroop) {
      drawGeneralSettings();
      GroupBox eventGroup(trNOOP("Battle Event"), "##orpg_troops_battle_event", {-FLT_MIN, -FLT_MIN});
      if (eventGroup.begin()) {
        m_troopsEditor.draw();
      }
      eventGroup.end();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBTroopsTab::drawGeneralSettings() {
  if (!m_characterSheet) {
    m_characterSheet.emplace("");
  }
  if (!m_characterButtonTexture) {
    m_characterButtonTexture.emplace();
    m_characterButtonTexture->setSize(340, 200);
    const auto& [uv0, uv1] = m_characterSheet->getRectForCharacter(0);
    const Point offset{static_cast<int>(uv0.x() * m_characterSheet->texture().width()), static_cast<int>(uv0.y() * m_characterSheet->texture().height())};
    m_characterButtonTexture->setTexturesToComposite({{m_characterSheet->texture(), {m_characterSheet->characterWidth(), m_characterSheet->characterHeight()}, offset}});
  }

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
    if (std::string name = m_selectedTroop->name(); ImGui::InputText("##orpg_troops_editor_name", &name)) {
      m_selectedTroop->setName(name);
    }
    // TODO: Auto-name, Change BG... and Battle Test... aren't implemented yet
    layout.addWidget();
    ImGui::Button(trNOOP("Auto-name"));
    layout.addWidget();
    ImGui::Button(trNOOP("Change BG..."));
    layout.addWidget();
    ImGui::Button(trNOOP("Battle Test..."));
  }

  {
    // The battle preview, the buttons that move enemies in and out of it and the enemies to pick from
    ImGui::HBoxLayout layout("##orpg_troops_members_layout", {ImGui::GetContentRegionAvail().x, 0});
    layout.addWidget();
    ImGui::ImageButtonEx(ImGui::GetID("##orpg_database_troops_image"), m_characterButtonTexture->get(), ImVec2(m_characterButtonTexture->size()), {0.f, 0.f}, {1.f, 1.f}, {}, {1.f, 1.f, 1.f, 1.f},
                         ImGuiButtonFlags_PressedOnDoubleClick);
    layout.addWidget();
    {
      // TODO: None of these are implemented yet
      ImGui::VBoxLayout buttons("##orpg_troops_member_buttons", {0, ImGui::GetDPIScaledValue(200.f)});
      buttons.addStretch();
      const float width = ImGui::CalcTextSize("Remove >").x + ImGui::GetStyle().FramePadding.x * 2;
      for (const char* label : {trNOOP("< Add"), trNOOP("Remove >"), trNOOP("Clear"), trNOOP("Align")}) {
        buttons.addWidget();
        ImGui::Button(label, {width, 0});
      }
      buttons.addStretch();
    }
    const float listWidth = layout.addWidget(1.f);
    if (ImGui::BeginChild("##orpg_enemies_editor_troops_enemies_list", {listWidth > 0 ? listWidth : ImGui::GetDPIScaledValue(200.f), ImGui::GetDPIScaledValue(200.f)}, ImGuiChildFlags_FrameStyle)) {
      for (auto& enemy : m_enemies->enemies()) {
        if (enemy.id() == 0) {
          continue;
        }
        if (ImGui::Selectable(Database::instance()->enemyNameAndId(enemy.id()).c_str(), &enemy == m_selectedEnemy) || (ImGui::IsItemFocused() && m_selectedEnemy != &enemy)) {
          m_selectedEnemy = &enemy;
        }
      }
    }
    ImGui::EndChild();
  }
  group.end();
}

std::optional<UndoRecord> DBTroopsTab::undoRecord() const {
  if (!m_selectedTroop) {
    return std::nullopt;
  }
  const int id = m_selectedTroop->id();
  return UndoRecord::make<Troop>(std::format("troop:{}", id), trFormat("Troop {:04}", id), [id] { return Database::instance()->troops->troop(id); });
}
