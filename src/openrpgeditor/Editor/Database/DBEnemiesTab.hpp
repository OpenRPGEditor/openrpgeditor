#pragma once
#include "Database/Armors.hpp"
#include "Database/Enemies.hpp"
#include "Database/Items.hpp"
#include "Database/Weapons.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/ActionsEditor.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"

#include "orei18n.hpp"

class Enemies;
class DBEnemiesTab final : public IDBCoreEditorTab<DBEnemiesTab> {
public:
  void draw() override;

  std::string objectName(const int index) const override { return m_enemies->enemy(index)->name(); }
  int getCount() const override { return m_enemies->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Enemies"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return Database::instance()->system && Database::instance()->enemies && Database::instance()->skills && Database::instance()->states; }

  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_enemies = &Database::instance()->enemies.value();
    selectEnemy(m_enemies->enemy(1));
  }

  bool isInitialized() const override { return m_enemies; }

private:
  void selectEnemy(Enemy* enemy);
  void drawGeneralSettings();
  void drawRewards();
  void drawDropDialog();
  std::string getDropString(int dropIndex, int kindId) const;

  Enemies* m_enemies = nullptr;
  Enemy* m_selectedEnemy{};
  RecordListBox m_enemyList{trNOOP("Enemies"), "##orpg_enemies_list"};
  ModalDialog m_dropDialog{"enemy_drop_dialog", 40, 8};
  bool m_dropDialogOpen{false};
  int m_dropSelection{0};
  std::optional<CheckeredCompositeTexture> m_characterButtonTexture;
  std::optional<CharacterSheet> m_characterSheet;
  TraitsEditor m_traitsEditor;
  ActionsEditor m_actionsEditor;
  std::optional<ItemPicker> item_picker;
  std::optional<ArmorPicker> armor_picker;
  std::optional<WeaponPicker> weapon_picker;
  std::vector<int> m_item{1, 1, 1};

  int m_dropIndex{0};
  int m_dropDenominator{1};
};