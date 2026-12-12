#pragma once
#include "Database/Armors.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Database/Items.hpp"
#include "Database/Weapons.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_ShopProcessing_Goods : EventCommandDialog<ShopProcessingGoodCommand> {
  Dialog_ShopProcessing_Goods() = delete;
  explicit Dialog_ShopProcessing_Goods(const std::string& name, const std::shared_ptr<ShopProcessingGoodCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShopProcessing_Goods", 40, 10, ImGuiWindowFlags_NoResize) {
    m_typeSelection = static_cast<int>(m_command->type);
    m_priceOperation = static_cast<int>(m_command->priceType);
    // ID
    if (m_command->type == ShopType::Armor) {
      m_armorBox.setup(m_command->id);
    } else if (m_command->type == ShopType::Weapon) {
      m_weaponBox.setup(m_command->id);
    } else {
      m_itemBox.setup(m_command->id);
    }
    // Price
    if (m_priceOperation == 0) {
      if (m_command->type == ShopType::Armor) {
        m_priceConstant = Database::instance()->armors->armor(m_armorBox.id())->price();
      } else if (m_command->type == ShopType::Weapon) {
        m_priceConstant = Database::instance()->weapons->weapon(m_weaponBox.id())->price();
      } else {
        m_priceConstant = Database::instance()->items->item(m_itemBox.id())->price();
      }
    } else {
      m_priceConstant = m_command->price;
    }
  }
  explicit Dialog_ShopProcessing_Goods(const std::string& name, int id, const int price, const int shopType, const int priceType)
  : EventCommandDialog(name, nullptr, "ShopProcessing_Goods", 40, 10, ImGuiWindowFlags_NoResize) {
    if (id < 1)
      id = 1;

    m_typeSelection = shopType;
    m_priceOperation = priceType;
    // ID
    if (shopType == 2) {
      m_armorBox.setup(id);
    } else if (shopType == 1) {
      m_weaponBox.setup(id);
    } else if (shopType == 0) {
      m_itemBox.setup(id);
    }

    // Price
    if (priceType == 0) {
      if (shopType == 2) {
        m_priceConstant = Database::instance()->armors->armor(m_armorBox.id())->price();
      } else if (shopType == 1) {
        m_priceConstant = Database::instance()->weapons->weapon(m_weaponBox.id())->price();
      } else if (shopType == 0) {
        m_priceConstant = Database::instance()->items->item(m_itemBox.id())->price();
      }
    } else {
      m_priceConstant = price;
    }
  }

protected:
  void drawContents() override;
  void save() override;

private:
  int m_typeSelection{0};
  GameObjectBox<ItemPicker> m_itemBox;
  GameObjectBox<WeaponPicker> m_weaponBox;
  GameObjectBox<ArmorPicker> m_armorBox;
  int m_priceOperation{0};
  int m_priceConstant{0};
};