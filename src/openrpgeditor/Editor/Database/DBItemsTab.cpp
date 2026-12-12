#include "Editor/Database/DBItemsTab.hpp"
#include "Database/Items.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Database/DBWidgets.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <misc/cpp/imgui_stdlib.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>

void DBItemsTab::draw() {
  if (!m_items) {
    return;
  }

  // The picker comes first so what it changes shows up in the same frame
  if (m_animationPicker) {
    if (const auto [closed, confirmed] = m_animationPicker->draw(); closed) {
      if (confirmed && m_selectedItem) {
        m_selectedItem->setAnimationId(m_animationPicker->selection());
      }
      m_animationPicker.reset();
    }
  }

  if (ImGui::BeginChild("#orpg_items_editor")) {
    const float listWidth = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
    if (ImGui::BeginChild("##orpg_items_editor_items", {listWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
      const auto ids = RecordListBox::allIds(m_items->count());
      const auto [selected, maximum] = m_itemList.draw(ids, m_items->count(), m_selectedItem ? m_selectedItem->id() : 0, [this](const int id) {
        const auto* item = m_items->item(id);
        return std::format("{:04} {}", id, item ? item->name() : "");
      });
      if (selected) {
        selectItem(m_items->item(*selected));
      }
      if (maximum) {
        const int id = m_selectedItem ? m_selectedItem->id() : 1;
        m_items->resize(*maximum);
        // The selected item may have been removed, the last one takes its place
        m_selectedItem = nullptr;
        selectItem(m_items->item(std::min(id, m_items->count())));
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##orpg_items_editor_items_item_properties") && m_selectedItem) {
      if (ImGui::BeginChild("##orpg_items_item_panel_left", {ImGui::GetContentRegionAvail().x / 2, 0.f}, ImGuiChildFlags_ResizeX)) {
        drawGeneralSettings();
        DBWidgets::InvocationGroup(*m_selectedItem, m_animationPicker);
      }
      ImGui::EndChild();
      ImGui::SameLine();
      if (ImGui::BeginChild("##orpg_items_item_panel_right")) {
        DBWidgets::DamageGroup(m_selectedItem->damage());
        // The note gets a third of what's left, the effects the rest
        const float noteHeight = std::max(ImGui::GetDPIScaledValue(150.f), ImGui::GetContentRegionAvail().y / 3);
        m_effectsEditor.draw({-FLT_MIN, ImGui::GetContentRegionAvail().y - noteHeight - ImGui::GetStyle().ItemSpacing.y});
        GroupBox noteGroup(trNOOP("Note"), "##orpg_items_note_group", {-FLT_MIN, -FLT_MIN});
        if (noteGroup.begin()) {
          if (std::string note = m_selectedItem->note(); ImGui::InputTextMultiline(std::format("##orpg_database_item_note{}", m_selectedItem->id()).c_str(), &note, {-FLT_MIN, -FLT_MIN})) {
            m_selectedItem->setNote(note);
          }
        }
        noteGroup.end();
      }
      ImGui::EndChild();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void DBItemsTab::selectItem(Item* item) {
  if (item == m_selectedItem) {
    return;
  }
  m_selectedItem = item;
  m_effectsEditor.setEffects(item ? &item->effects() : nullptr);
  // The icon is composited again for the new item
  m_itemButtonTexture.reset();
}

void DBItemsTab::drawGeneralSettings() {
  GroupBox group(trNOOP("General Settings"), "##orpg_items_general_settings", {-FLT_MIN, 0});
  if (group.begin()) {
    ImGui::FormLayout form("##orpg_items_general_settings_form");
    form.addRow(trNOOP("Name"));
    if (std::string name = m_selectedItem->name(); ImGui::InputText("##orpg_items_editor_name", &name)) {
      m_selectedItem->setName(name);
    }
    form.addRow(trNOOP("Icon"));
    DBWidgets::IconField("##orpg_database_items_image", m_itemButtonTexture, m_itemSheet, m_selectedItem->iconIndex(), 48);
    form.addRow(trNOOP("Description"));
    if (std::string description = m_selectedItem->description();
        ImGui::InputTextMultiline("##orpg_database_items_description", &description, {-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2})) {
      m_selectedItem->setDescription(description);
    }
    form.addRow(trNOOP("Item Type"));
    if (auto itype = static_cast<ItemType>(m_selectedItem->itypeId()); DBWidgets::EnumCombo("##orpg_database_items_itype", itype)) {
      m_selectedItem->setItypeId(static_cast<int>(itype));
    }
    form.addRow(trNOOP("Price"));
    if (int price = m_selectedItem->price(); ImGui::SpinInt("##orpg_database_items_price", &price)) {
      m_selectedItem->setPrice(std::clamp(price, 0, 999999));
    }
    form.addRow(trNOOP("Consumable"));
    if (bool consumable = m_selectedItem->consumable(); ImGui::Checkbox("##orpg_database_items_consumable", &consumable)) {
      m_selectedItem->setConsumable(consumable);
    }
    form.addRow(trNOOP("Scope"));
    if (Scope scope = m_selectedItem->scope(); DBWidgets::EnumCombo("##orpg_database_items_scopelist", scope)) {
      m_selectedItem->setScope(scope);
    }
    form.addRow(trNOOP("Occasion"));
    if (Occasion occasion = m_selectedItem->occasion(); DBWidgets::EnumCombo("##orpg_database_items_occasionlist", occasion)) {
      m_selectedItem->setOccasion(occasion);
    }
  }
  group.end();
}

std::optional<UndoRecord> DBItemsTab::undoRecord() const {
  if (!m_selectedItem) {
    return std::nullopt;
  }
  const int id = m_selectedItem->id();
  return UndoRecord::make<Item>(std::format("item:{}", id), trFormat("Item {:04}", id), [id] { return Database::instance()->items->item(id); });
}
