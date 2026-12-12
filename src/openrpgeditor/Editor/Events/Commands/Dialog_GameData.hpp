#pragma once
#include "Database/Class.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/ControlVariables.hpp"
#include "Database/Items.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Events/Commands/IEventDialogController.hpp"

struct Dialog_GameData : IEventDialogController {
  Dialog_GameData() = delete;
  explicit Dialog_GameData(const std::string& name, const int type, const int rawSource, const int value = 0, const int troopId = 0)
  : IEventDialogController(name)
  , m_troopId(troopId)
  , m_type(type) {
    m_enemyBox.setTroopId(m_troopId);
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
      m_actorValue = value;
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
    m_command.gameData.value = 0;
  }
  std::tuple<bool, bool> draw() override;

  ControlVariables& getData() { return m_command; }
  const ControlVariables& getData() const { return m_command; }

private:
  void drawPickers();
  int m_troopId{0};
  bool m_confirmed{false};

  int m_type;

  GameObjectBox<ItemPicker> m_itemBox;
  GameObjectBox<WeaponPicker> m_weaponBox;
  GameObjectBox<ArmorPicker> m_armorBox;
  int m_actorValue{1};
  int m_actorSource{0};
  TroopMemberBox m_enemyBox{false};
  int m_enemySource{0};
  int m_characterValue{-1};
  int m_characterSource{0};
  int m_partyValue{0};
  int m_otherValue{0};

  static constexpr auto ActorData = magic_enum::enum_values<ActorDataSource>();
  static constexpr auto EnemyData = magic_enum::enum_values<EnemyDataSource>();
  static constexpr auto CharacterData = magic_enum::enum_values<CharacterDataSource>();
  static constexpr auto OtherSource = magic_enum::enum_values<OtherDataSource>();

  ControlVariables m_command;
  std::optional<ActorPicker> m_actorPicker;
};