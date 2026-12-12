#include "Editor/Events/Commands/Dialog_ShopProcessing.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>

#include <format>

namespace {
std::string goodName(const ShopProcessingGoodCommand& good) {
  switch (good.type) {
  case ShopType::Armor:
    return Database::instance()->armorName(good.id);
  case ShopType::Item:
    return Database::instance()->itemName(good.id);
  default:
    return Database::instance()->weaponName(good.id);
  }
}

// What the good costs: its own price, or the price in the database
std::string goodPrice(const ShopProcessingGoodCommand& good) {
  if (good.priceType == PriceType::Specific) {
    return std::to_string(good.price);
  }
  const auto* db = Database::instance();
  switch (good.type) {
  case ShopType::Armor:
    return std::to_string(db->armors->armor(good.id) ? db->armors->armor(good.id)->price() : 0);
  case ShopType::Item:
    return std::to_string(db->items->item(good.id) ? db->items->item(good.id)->price() : 0);
  default:
    return std::to_string(db->weapons->weapon(good.id) ? db->weapons->weapon(good.id)->price() : 0);
  }
}
} // namespace

void Dialog_ShopProcessing::drawContents() {
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Delete) && m_selection >= 0 && m_selection < static_cast<int>(m_goods.size())) {
    m_goods.erase(m_goods.begin() + m_selection);
    if (m_selection >= static_cast<int>(m_goods.size())) {
      m_selection = std::max<int>(-1, static_cast<int>(m_goods.size()) - 1);
    }
  }

  constexpr auto rowFlags = ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick;
  if (ImGui::BeginTable("##shop_processing_main", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY,
                        ImVec2{-1, ImGui::GetFrameHeightWithSpacing() * 8})) {
    ImGui::TableSetupScrollFreeze(2, 1);
    ImGui::TableSetupColumn(trNOOP("Merchandise"), ImGuiTableColumnFlags_WidthStretch, 0.5f);
    ImGui::TableSetupColumn(trNOOP("Price"), ImGuiTableColumnFlags_WidthStretch, 0.5f);
    ImGui::TableHeadersRow();

    // Double clicking a good edits it, double clicking the empty row at the end adds one
    for (int n = 0; n < static_cast<int>(m_goods.size()); n++) {
      ImGui::TableNextRow();
      if (ImGui::TableNextColumn()) {
        const bool selected = m_selection == n;
        if (ImGui::SelectableWithBorder(std::format("{}##{}", goodName(*m_goods[n]), n).c_str(), selected, rowFlags)) {
          if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
            m_goodsDialog.emplace(trNOOP("Goods Processing"), m_goods[n]);
            m_goodsDialog->setOpen(true);
          }
          m_selection = n;
        }
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      if (ImGui::TableNextColumn()) {
        ImGui::TextUnformatted(goodPrice(*m_goods[n]).c_str());
      }
    }

    ImGui::TableNextRow();
    if (ImGui::TableNextColumn()) {
      const bool selected = m_selection == -1;
      if (ImGui::SelectableWithBorder("##dummy_shop_processing_selection", selected, rowFlags)) {
        if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
          m_goodsDialog.emplace(trNOOP("Goods Processing"));
          m_goodsDialog->setOpen(true);
        }
        m_selection = -1;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::TableNextColumn();
    ImGui::EndTable();
  }
  // A shop without goods isn't a valid command; unlike MV, OK waits for one rather than making it
  setOkEnabled(!m_goods.empty());
}

void Dialog_ShopProcessing::drawButtonBoxAddons(ImGui::HBoxLayout& layout) { ImGui::Checkbox(trNOOP("Purchase Only"), &m_purchaseOnly); }

void Dialog_ShopProcessing::save() {
  // The first good is the command's, the rest follow it
  const auto& first = m_goods.front();
  m_command->id = first->id;
  m_command->priceType = first->priceType;
  m_command->type = first->type;
  m_command->price = first->price;
  m_command->purchaseOnly = m_purchaseOnly;
  m_command->goods.assign(m_goods.begin() + 1, m_goods.end());
}

void Dialog_ShopProcessing::drawPickers() {
  if (!m_goodsDialog) {
    return;
  }
  if (const auto [closed, confirmed] = m_goodsDialog->draw(); closed) {
    if (confirmed && m_selection == -1) {
      m_goods.emplace_back(std::dynamic_pointer_cast<ShopProcessingGoodCommand>(m_goodsDialog->getCommand()->clone()));
      m_selection = std::max<int>(0, static_cast<int>(m_goods.size()) - 1);
    }
    m_goodsDialog.reset();
  }
}
