#pragma once
#include "Database/Armors.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/IconSheet.hpp"

#include "orei18n.hpp"

struct DBArmorsTab final : public IDBCoreEditorTab<DBArmorsTab> {
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_armors->armor(index)->name(); }
  int getCount() const override { return m_armors->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Armors"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return Database::instance()->armors && Database::instance()->system; }
  void initialize() override {
    if (!isReady()) {
      return;
    }

    m_armors = &Database::instance()->armors.value();
    selectArmor(m_armors->armor(1));
  }

  bool isInitialized() const override { return m_armors != nullptr; }

private:
  void selectArmor(Armor* armor);
  void drawGeneralSettings();

  Armors* m_armors{};
  Armor* m_selectedArmor{};
  RecordListBox m_armorList{trNOOP("Armors"), "##orpg_armors_list"};
  std::optional<CheckeredCompositeTexture> m_itemButtonTexture;
  std::optional<IconSheet> m_itemSheet;
  TraitsEditor m_traitsEditor;
};