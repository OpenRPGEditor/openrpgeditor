#pragma once
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Widgets/CharacterPicker.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/GameWindowBackground.hpp"

#include "Database/Actor.hpp"
#include "Database/System.hpp"

/* TODO: Move this somewhere else */
enum class AudioType {
  BackgroundMusic,
  Melody,
  SoundEffect,
};

class System;
struct DBSystemTab final : IDBCoreEditorTab<DBSystemTab> {
  void draw() override;

  [[nodiscard]] std::string tabName() const override { return tr("System"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return !!Database::instance()->system; }
  bool isInitialized() const override { return m_system; }
  void initialize() override {
    if (!isReady()) {
      return;
    }

    m_system = &Database::instance()->system.value();
  }

private:
  static void addAudioRow(const Audio& audio, const std::string& type, AudioType audioType);
  void drawStartingParty(float height);
  void drawGameTitle();
  void drawVehicleImages();
  void drawOptions();
  void drawMagicSkills(float height);
  void drawMusic();
  void drawSounds(float height);
  void drawMenuCommands();
  void drawAttackMotions(float height);
  void drawStartingPositions();
  void drawTitleScreen();

  System* m_system{};
  std::optional<CharacterSheet> m_boatSheet;
  std::optional<CharacterSheet> m_airshipSheet;
  std::optional<CharacterSheet> m_shipSheet;
  CharacterSheet* m_currentSheet = nullptr;
  std::optional<CharacterPicker> m_characterPicker;
  std::optional<GameWindowBackground> m_gameWindowBackground = GameWindowBackground(192, 192);
  std::optional<CheckeredCompositeTexture> m_boatButtonTexture;
  std::optional<CheckeredCompositeTexture> m_shipButtonTexture;
  std::optional<CheckeredCompositeTexture> m_airshipButtonTexture;
  std::optional<ActorPicker> m_actorsPicker;
  std::optional<VariableSwitchPicker> m_skillTypePicker;
  std::optional<ImagePicker> m_titleImagePicker;
  int m_selectedActor = -1;
  int m_selectedSkill = -1;
  int m_selectedMusic = -1;
  int m_selectedSound = -1;
  int m_selectedMotion = -1;
};
