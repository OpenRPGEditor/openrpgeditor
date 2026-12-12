#include "Editor/Events/Commands/Dialog_GameData.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/EnumCombo.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <format>

Dialog_GameData::Dialog_GameData(const std::string& name, const int type, const int rawSource, const int value, const int troopId)
: EventCommandDialog(name, nullptr, "GameData", 48, 11, ImGuiWindowFlags_NoResize)
, m_troopId(troopId)
, m_type(type) {
  m_enemyBox.setTroopId(m_troopId);
  m_actorBox.setup(1);
  switch (static_cast<GameDataType>(m_type)) {
  case GameDataType::Item:
    m_itemBox.setup(value);
    break;
  case GameDataType::Weapon:
    m_weaponBox.setup(value);
    break;
  case GameDataType::Armor:
    m_armorBox.setup(value);
    break;
  case GameDataType::Actor:
    m_actorSource = rawSource;
    m_actorBox.setup(value);
    break;
  case GameDataType::Enemy:
    m_enemySource = rawSource;
    m_enemyBox.setup(value);
    break;
  case GameDataType::Character:
    m_characterSource = rawSource;
    m_characterValue = value;
    break;
  case GameDataType::Party:
    m_partyValue = value;
    break;
  case GameDataType::Other:
    m_otherValue = value;
    break;
  }
}

void Dialog_GameData::drawContents() {
  GroupBox gameDataGroup("", "##game_data_group_box", {-1, 0});
  if (!gameDataGroup.begin()) {
    gameDataGroup.end();
    return;
  }
  {
    ImGui::HBoxLayout innerLayout("##game_data_inner_layout");
    {
      ImGui::VBoxLayout innerRadiosLayout("##game_data_inner_radios", {-1, -1}, 0);
      for (const auto& [label, type] : {std::pair{trNOOP("Item"), GameDataType::Item},
                                        {trNOOP("Weapon"), GameDataType::Weapon},
                                        {trNOOP("Armor"), GameDataType::Armor},
                                        {trNOOP("Actor"), GameDataType::Actor},
                                        {trNOOP("Enemy"), GameDataType::Enemy},
                                        {trNOOP("Character"), GameDataType::Character},
                                        {trNOOP("Party"), GameDataType::Party},
                                        {trNOOP("Other"), GameDataType::Other}}) {
        ImGui::RadioButton(label, &m_type, static_cast<int>(type));
      }
    }
    ImGui::VBoxLayout innerValuesLayout("##game_data_inner_values", {-1, -1}, 0);
    // Each row is only filled in for the type that's chosen
    const auto row = [this](const char* id, const GameDataType type, const auto& draw) {
      ImGui::HBoxLayout rowLayout(id);
      const bool chosen = m_type == static_cast<int>(type);
      ImGui::BeginDisabled(!chosen);
      draw(chosen, ImGui::GetContentRegionAvail().x * .55f);
      ImGui::EndDisabled();
    };
    row("##game_data_item", GameDataType::Item, [this](bool, const float width) {
      m_itemBox.draw(width);
      ImGui::TextUnformatted(trNOOP("(Possession Count)"));
    });
    row("##game_data_weapon", GameDataType::Weapon, [this](bool, const float width) {
      m_weaponBox.draw(width);
      ImGui::TextUnformatted(trNOOP("(Possession Count)"));
    });
    row("##game_data_armor", GameDataType::Armor, [this](bool, const float width) {
      m_armorBox.draw(width);
      ImGui::TextUnformatted(trNOOP("(Possession Count)"));
    });
    row("##game_data_actor", GameDataType::Actor, [this](const bool chosen, const float width) {
      m_actorBox.draw(width);
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo<ActorDataSource>("##game_data_actor_source", m_actorSource, chosen ? nullptr : "");
    });
    row("##game_data_enemy", GameDataType::Enemy, [this](const bool chosen, const float width) {
      m_enemyBox.draw(width);
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo<EnemyDataSource>("##game_data_enemy_source", m_enemySource, chosen ? nullptr : "");
    });
    row("##game_data_character", GameDataType::Character, [this](const bool chosen, const float width) {
      ImGui::SetNextItemWidth(width);
      if (ImGui::BeginCombo("##game_data_character_list", chosen ? Database::instance()->eventNameOrId(m_characterValue).c_str() : "")) {
        // The player, this event, and the events of the map that's open, if there is one
        MapInfo* mapInfo = Database::instance()->mapInfos->currentMap();
        Map* map = mapInfo ? mapInfo->map() : nullptr;
        const int count = map ? static_cast<int>(map->events().size()) : 1;
        for (int i = -1; i < count; ++i) {
          if (i > 0 && !map->event(i)) {
            continue;
          }
          if (ImGui::Selectable(Database::instance()->eventNameOrId(i).c_str(), i == m_characterValue)) {
            m_characterValue = i;
          }
        }
        ImGui::EndCombo();
      }
      ImGui::SetNextItemWidth(-1);
      ImGui::EnumCombo<CharacterDataSource>("##game_data_character_source", m_characterSource, chosen ? nullptr : "");
    });
    row("##game_data_party", GameDataType::Party, [this](const bool chosen, const float width) {
      ImGui::SetNextItemWidth(width);
      if (ImGui::BeginCombo("##game_data_party", chosen ? trFormat("Member #{}", m_partyValue + 1).c_str() : "")) {
        for (int n = 0; n < 8; n++) {
          const bool isSelected = m_partyValue == n;
          if (ImGui::Selectable(trFormat("Member #{}", n + 1).c_str(), isSelected)) {
            m_partyValue = n;
          }
          if (isSelected) {
            ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
      ImGui::TextUnformatted(trNOOP("(Actor ID)"));
    });
    row("##game_data_other", GameDataType::Other, [this](const bool chosen, const float width) {
      ImGui::SetNextItemWidth(width);
      ImGui::EnumCombo<OtherDataSource>("##game_data_other", m_otherValue, chosen ? nullptr : "");
    });
  }
  gameDataGroup.end();
}

void Dialog_GameData::save() {
  auto& gameData = m_command->gameData;
  gameData.type = static_cast<GameDataType>(m_type);
  gameData.rawSource = 0;
  gameData.value = 0;
  switch (gameData.type) {
  case GameDataType::Item:
    gameData.value = m_itemBox.id();
    break;
  case GameDataType::Weapon:
    gameData.value = m_weaponBox.id();
    break;
  case GameDataType::Armor:
    gameData.value = m_armorBox.id();
    break;
  case GameDataType::Actor:
    gameData.rawSource = m_actorSource;
    gameData.value = m_actorBox.id();
    break;
  case GameDataType::Enemy:
    gameData.rawSource = m_enemySource;
    gameData.value = m_enemyBox.member();
    break;
  case GameDataType::Character:
    gameData.rawSource = m_characterSource;
    gameData.value = m_characterValue;
    break;
  case GameDataType::Party:
    gameData.value = m_partyValue;
    break;
  case GameDataType::Other:
    gameData.otherSource = static_cast<OtherDataSource>(m_otherValue);
    break;
  }
}
