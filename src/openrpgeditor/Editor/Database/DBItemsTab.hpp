#pragma once
#include "Database/Animation.hpp"
#include "Database/Items.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/EffectsEditor.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/IconSheet.hpp"

#include "orei18n.hpp"

class Items;
class DBItemsTab final : public IDBCoreEditorTab<DBItemsTab> {
public:
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_items->item(index)->name(); }
  int getCount() const override { return m_items->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Items"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return !!Database::instance()->items; }
  bool isInitialized() const override { return m_items; }

  void initialize() override {
    if (!isReady()) {
      return;
    }

    m_items = &Database::instance()->items.value();
    selectItem(m_items->item(1));
  }

private:
  void selectItem(Item* item);
  void drawGeneralSettings();

  Items* m_items{};
  Item* m_selectedItem{};
  RecordListBox m_itemList{trNOOP("Items"), "##orpg_items_list"};
  std::optional<CheckeredCompositeTexture> m_itemButtonTexture;
  std::optional<IconSheet> m_itemSheet;
  EffectsEditor m_effectsEditor;
  std::optional<AnimationPicker> m_animationPicker;
};