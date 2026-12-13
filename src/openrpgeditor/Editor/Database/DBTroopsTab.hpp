#pragma once
#include "Database/Actor.hpp"
#include "Database/Enemies.hpp"
#include "Database/Enemy.hpp"
#include "Database/Troops.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/TroopPreview.hpp"
#include "Editor/Events/Troops/TroopsEVEditor.hpp"
#include "Editor/Widgets/ImagePicker.hpp"

#include "orei18n.hpp"

class Troops;
struct DBTroopsTab final : IDBCoreEditorTab<DBTroopsTab> {
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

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
  }

  bool isInitialized() const override { return m_troops && m_enemies; }

private:
  void selectTroop(Troop* troop);
  void drawGeneralSettings();
  void drawMembers();
  void drawBattlebackPicker();
  // Lines the troop's enemies up across the screen
  void alignMembers();
  void addMember(int enemyId);

  Troops* m_troops = nullptr;
  Troop* m_selectedTroop{};
  RecordListBox m_troopList{trNOOP("Troops"), "##orpg_troops_list"};
  Enemies* m_enemies = nullptr;
  Enemy* m_selectedEnemy{};
  TroopPreview m_preview;
  std::optional<ImagePicker> m_battlebackPicker;
  TroopsEVEditor m_troopsEditor;
};
