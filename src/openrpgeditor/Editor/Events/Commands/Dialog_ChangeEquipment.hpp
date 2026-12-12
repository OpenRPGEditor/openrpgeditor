#pragma once
#include "Database/Actor.hpp"
#include "Database/Enemy.hpp"
#include "Database/EventCommands/ChangeEquipment.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ChangeEquipment : EventCommandDialog<ChangeEquipmentCommand> {
  Dialog_ChangeEquipment() = delete;
  explicit Dialog_ChangeEquipment(const std::string& name, const std::shared_ptr<ChangeEquipmentCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ChangeEquipment", 29, 9) {
    m_actorBox.setup(m_command->actorId);
    m_equipmentType = m_command->equipType;
    m_equipmentItem = m_command->equipment;
    makeEquipTypeList();
  }

protected:
  void drawContents() override;
  void save() override;

private:
  void makeEquipableItemList();
  void makeEquipTypeList();
  int m_equipmentType;
  int m_equipmentItem;
  GameObjectBox<ActorPicker> m_actorBox;

  std::vector<int> m_equipableItems;
  std::vector<std::string> m_equipmentTypes;
};