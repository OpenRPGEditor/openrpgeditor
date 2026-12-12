#pragma once
#include "Database/EventCommands/ShopProcessing.hpp"
#include "Editor/Events/Commands/Dialog_ShopProcessing_Goods.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

#include <optional>

struct Dialog_ShopProcessing : EventCommandDialog<ShopProcessingCommand> {
  Dialog_ShopProcessing() = delete;
  explicit Dialog_ShopProcessing(const std::string& name, const std::shared_ptr<ShopProcessingCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "ShopProcessing", 60, 10) {
    if (cmd) {
      // The command is the first good, the rest follow it
      const auto& good = m_goods.emplace_back(std::make_shared<ShopProcessingGoodCommand>());
      good->id = m_command->id;
      good->type = m_command->type;
      good->price = m_command->price;
      good->priceType = m_command->priceType;
      for (const auto& g : m_command->goods) {
        m_goods.emplace_back(std::dynamic_pointer_cast<ShopProcessingGoodCommand>(g->clone()));
      }
    }
    m_purchaseOnly = m_command->purchaseOnly;
  }

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  // -1 is the empty row at the end, for adding goods
  int m_selection{0};
  std::vector<std::shared_ptr<ShopProcessingGoodCommand>> m_goods;
  bool m_purchaseOnly;
  std::optional<Dialog_ShopProcessing_Goods> m_goodsDialog;
};
