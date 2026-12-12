#pragma once
#include "Database/EventCommands/ControlVariables.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"

/**
 * Control Variables' Game Data: which value from the game a variable is set from. It edits a ControlVariables of its
 * own, whose gameData is what was chosen once it's confirmed.
 */
struct Dialog_GameData : EventCommandDialog<ControlVariables> {
  Dialog_GameData() = delete;
  explicit Dialog_GameData(const std::string& name, int type, int rawSource, int value = 0, int troopId = 0);

  [[nodiscard]] const ControlVariables& getData() const { return *m_command; }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_troopId{0};
  int m_type;

  GameObjectBox<ItemPicker> m_itemBox;
  GameObjectBox<WeaponPicker> m_weaponBox;
  GameObjectBox<ArmorPicker> m_armorBox;
  GameObjectBox<ActorPicker> m_actorBox;
  int m_actorSource{0};
  TroopMemberBox m_enemyBox{false};
  int m_enemySource{0};
  int m_characterValue{-1};
  int m_characterSource{0};
  int m_partyValue{0};
  int m_otherValue{0};
};
