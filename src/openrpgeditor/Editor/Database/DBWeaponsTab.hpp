#pragma once
#include "Database/Animation.hpp"
#include "Database/Weapons.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/IconSheet.hpp"

#include "orei18n.hpp"

class Weapons;
struct DBWeaponsTab final : IDBCoreEditorTab<DBWeaponsTab> {
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_weapons->weapon(index)->name(); }

  int getCount() const override { return m_weapons->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Weapons"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return !!Database::instance()->weapons; }
  bool isInitialized() const override { return m_weapons; }

  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_weapons = &Database::instance()->weapons.value();
    selectWeapon(m_weapons->weapon(1));
  }

private:
  void selectWeapon(Weapon* weapon);
  void drawGeneralSettings();

  Weapons* m_weapons{};
  Weapon* m_selectedWeapon{};
  RecordListBox m_weaponList{trNOOP("Weapons"), "##orpg_weapons_list"};
  std::optional<CheckeredCompositeTexture> m_itemButtonTexture;
  std::optional<IconSheet> m_itemSheet;
  TraitsEditor m_traitsEditor;
  std::optional<AnimationPicker> m_animationPicker;
};