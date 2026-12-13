#pragma once
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Database/TraitsEditor.hpp"

#include "Database/Actors.hpp"

#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Widgets/ImageButtons.hpp"
#include "orei18n.hpp"
#include <optional>

class DBActorsTab final : public IDBCoreEditorTab<DBActorsTab> {
public:
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_actors->actor(index)->name(); }
  int getCount() const override { return m_actors->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Actors"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return Database::instance()->actors && Database::instance()->system && Database::instance()->classes; }
  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_actors = &Database::instance()->actors.value();

    selectActor(m_actors->actor(1));
  }

  bool isInitialized() const override { return m_actors; }

private:
  void selectActor(Actor* actor);
  void drawGeneralSettings();
  void drawImages();
  void drawInitialEquipment();
  void drawEquipmentDialog();
  void drawPickers();

  Actors* m_actors = nullptr;
  Actor* m_selectedActor{};
  RecordListBox m_actorList{trNOOP("Actors"), "##orpg_actors_list"};
  ModalDialog m_equipDialog{"actor_equipment_dialog", 40, 4};
  bool m_showEquipEdit = false;
  int m_selectedEquip = 0;
  int m_chosenDataId = 0;
  int m_chosenEquipId = 0;
  FaceImageButton m_face;
  CharacterImageButton m_character;
  BattlerImageButton m_battler;
  TraitsEditor m_traitsEditor;
};
