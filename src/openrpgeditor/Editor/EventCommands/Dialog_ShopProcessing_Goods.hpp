#pragma once
#include "Database/Armors.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Database/Items.hpp"
#include "Database/Weapons.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/EventCommands/EventCommandDialog.hpp"

struct Dialog_ShopProcessing_Goods : EventCommandDialog<ShopProcessingGoodCommand> {
  Dialog_ShopProcessing_Goods() = delete;
  explicit Dialog_ShopProcessing_Goods(const std::string& name, const std::shared_ptr<ShopProcessingGoodCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShopProcessing_Goods", 40, 10, ImGuiWindowFlags_NoResize) {
    m_typeSelection = static_cast<int>(m_command->type);
    m_priceOperation = static_cast<int>(m_command->priceType);
    // ID
    if (m_command->type == ShopType::Armor) {
      m_armorSelection = m_command->id;
    } else if (m_command->type == ShopType::Weapon) {
      m_weaponSelection = m_command->id;
    } else {
      m_itemSelection = m_command->id;
    }
    // Price
    if (m_priceOperation == 0) {
      if (m_command->type == ShopType::Armor) {
        m_priceConstant = Database::instance()->armors->armor(m_armorSelection)->price();
      } else if (m_command->type == ShopType::Weapon) {
        m_priceConstant = Database::instance()->weapons->weapon(m_weaponSelection)->price();
      } else {
        m_priceConstant = Database::instance()->items->item(m_itemSelection)->price();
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
      m_armorSelection = id;
    } else if (shopType == 1) {
      m_weaponSelection = id;
    } else if (shopType == 0) {
      m_itemSelection = id;
    }

    // Price
    if (priceType == 0) {
      if (shopType == 2) {
        m_priceConstant = Database::instance()->armors->armor(m_armorSelection)->price();
      } else if (shopType == 1) {
        m_priceConstant = Database::instance()->weapons->weapon(m_weaponSelection)->price();
      } else if (shopType == 0) {
        m_priceConstant = Database::instance()->items->item(m_itemSelection)->price();
      }
    } else {
      m_priceConstant = price;
    }
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void save() override;

private:
  int m_typeSelection{0};
  int m_itemSelection{1};
  int m_weaponSelection{1};
  int m_armorSelection{1};
  int m_priceOperation{0};
  int m_priceConstant{0};

  std::optional<ItemPicker> m_itemPicker;
  std::optional<WeaponPicker> m_weaponPicker;
  std::optional<ArmorPicker> m_armorPicker;
};