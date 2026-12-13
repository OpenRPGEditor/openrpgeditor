#pragma once
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Dialogs/ModalDialog.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/TraitsEditor.hpp"
#include "Editor/Database/IDBEditorTab.hpp"

#include "Database/Classes.hpp"

#include <array>
#include "orei18n.hpp"

class DBClassesTab final : public IDBCoreEditorTab<DBClassesTab> {
public:
  enum class ExperienceGraphMode {
    Total,
    Next,
  };

  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_classes->classType(index)->name(); }
  int getCount() const override { return m_classes->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Classes"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  [[nodiscard]] bool isReady() const override { return Database::instance()->system && Database::instance()->skills && Database::instance()->states && Database::instance()->classes; }
  void initialize() override {
    if (!isReady()) {
      return;
    }
    m_classes = &Database::instance()->classes.value();

    selectClass(m_classes->classType(1));
  }
  [[nodiscard]] bool isInitialized() const override { return m_classes != nullptr; }

private:
  void drawExperienceGraph(ExperienceGraphMode mode);
  void drawExpDialog();
  void selectClass(Class* class_);
  void drawGeneralSettings();
  void drawParameterCurves();
  void drawSkillsToLearn();

  Classes* m_classes = nullptr;
  Class* m_selectedClass{};
  RecordListBox m_classList{trNOOP("Classes"), "##orpg_classes_list"};
  ModalDialog m_expDialog{"class_exp_curve_dialog", 110, 12};
  bool m_expDialogOpen{false};
  TraitsEditor m_traitsEditor;
  std::array<int, 4> m_expWorkValues{};
};