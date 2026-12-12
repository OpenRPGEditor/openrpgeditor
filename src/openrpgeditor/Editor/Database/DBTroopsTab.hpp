#pragma once
#include "Database/Actor.hpp"
#include "Database/Enemies.hpp"
#include "Database/Enemy.hpp"
#include "Database/Troops.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Events/Troops/TroopsEVEditor.hpp"

#include "orei18n.hpp"

class Troops;
struct DBTroopsTab final : IDBCoreEditorTab<DBTroopsTab> {
  void draw() override;

  std::string objectName(const int index) const override { return m_troops->troop(index)->name(); }
  int getCount() const override { return m_troops->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Troops"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return Database::instance()->enemies && Database::instance()->troops; }

  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_troops = &Database::instance()->troops.value();
    m_enemies = &Database::instance()->enemies.value();
    /* FIXME: Currently causes a crash */
    // m_troopsEditor.setTroop(m_troops->troop(1));
    // m_selectedTroop = m_troops->troop(1);
  }

  bool isInitialized() const override { return m_troops && m_enemies; }

private:
  void drawGeneralSettings();

  Troops* m_troops = nullptr;
  Troop* m_selectedTroop{};
  RecordListBox m_troopList{trNOOP("Troops"), "##orpg_troops_list"};
  Enemies* m_enemies = nullptr;
  Enemy* m_selectedEnemy{};
  int m_selectedPage = 0;
  std::vector<TroopsEVPage> m_pages;

  std::optional<CheckeredCompositeTexture> m_characterButtonTexture;
  std::optional<CharacterSheet> m_characterSheet;

  TroopsEVEditor m_troopsEditor{nullptr};
};
