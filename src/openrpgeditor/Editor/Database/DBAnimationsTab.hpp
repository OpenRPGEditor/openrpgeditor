#pragma once
#include "Database/Animations.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Widgets/AudioEditor.hpp"
#include "Editor/Widgets/ColorFlashPicker.hpp"
#include "Editor/Widgets/ImagePicker.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/Texture.hpp"
#include "Editor/Project/Sound.hpp"

#include "orei18n.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

class DatabaseEditor;
class Animations;
class DBAnimationsTab final : public IDBCoreEditorTab<DBAnimationsTab> {
public:
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_animations->animation(index)->name(); }
  int getCount() const override { return m_animations->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Animations"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;
  bool isExperimental() const override { return true; }

  [[nodiscard]] bool isReady() const override { return !!Database::instance()->animations; }
  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_animations = &Database::instance()->animations.value();
    selectAnimation(m_animations->animation(1));
  }

  bool isInitialized() const override { return m_animations; }

private:
  // A flash being shown in the preview: its color and intensity, and how many game frames it has left of how many
  struct Flash {
    std::array<int, 4> color;
    float remaining;
    float duration;
  };

  void selectAnimation(Animation* animation);
  [[nodiscard]] int frameCount() const;
  void drawGeneralSettings();
  void drawPreview(float height);
  void drawFrame(const ImVec2& canvasMin, const ImVec2& canvasSize);
  void loadSheets();
  void drawTimings(float height);
  void editTiming(int index);
  void drawTimingDialog();
  void play();
  void stop();
  void updatePlayback();
  void startTimings(int frame);

  Animations* m_animations = nullptr;
  Animation* m_selectedAnimation{};
  RecordListBox m_animationList{trNOOP("Animations"), "##orpg_animations_list"};

  std::optional<ImagePicker> m_imagePicker;
  int m_pickerSelection{};

  // The preview
  int m_frame{0};
  bool m_playing{false};
  float m_frameTime{0.f};
  std::array<std::string, 2> m_sheetNames;
  std::array<Texture, 2> m_sheets;
  std::vector<Sound> m_sounds;
  std::optional<Flash> m_screenFlash;
  std::optional<Flash> m_targetFlash;
  bool m_hideTarget{false};
  float m_hideTargetRemaining{0.f};

  // The timings and the dialog that edits them
  int m_selectedTiming{-1};
  ModalDialog m_timingDialog{"animation_timing_dialog", 50, 16};
  bool m_timingDialogOpen{false};
  int m_editIndex{-1};
  Animation::Timing m_editTiming;
  Audio m_editSe;
  std::optional<AudioEditor> m_sePicker;
  ColorFlashPicker m_colorPicker;
};
