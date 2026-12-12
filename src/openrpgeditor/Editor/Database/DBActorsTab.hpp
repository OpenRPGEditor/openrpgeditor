#pragma once
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Widgets/FacePicker.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/FaceSheet.hpp"
#include "Editor/Graphics/SideViewBattlerSheet.hpp"

#include "Database/Actors.hpp"

#include "Editor/Widgets/CharacterPicker.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include <optional>
#include "orei18n.hpp"

class DBActorsTab final : public IDBCoreEditorTab<DBActorsTab> {
public:
  void draw() override;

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
  std::optional<FaceSheet> m_faceSheet;
  std::optional<CharacterSheet> m_characterSheet;
  std::optional<SideViewBattlerSheet> m_battlerSheet;
  std::optional<CheckeredCompositeTexture> m_faceButton;
  std::optional<CheckeredCompositeTexture> m_actorButton;
  std::optional<CharacterPicker> m_actorPicker;
  std::optional<CheckeredCompositeTexture> m_battlerButton;
  std::optional<ImagePicker> m_battlerPicker;
  std::optional<FacePicker> m_facePicker;
  TraitsEditor m_traitsEditor;
};
