#pragma once
#include "Editor/Database/EffectsEditor.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Database/RecordListBox.hpp"
#include "Editor/Database/DBCommonEventsTab.hpp"
#include "Editor/Database/IDBEditorTab.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"
#include "Editor/Graphics/IconSheet.hpp"

#include "Database/Animation.hpp"
#include "Database/Skills.hpp"

#include "orei18n.hpp"

class DBSkillsTab final : public IDBCoreEditorTab<DBSkillsTab> {
public:
  void draw() override;
  [[nodiscard]] bool hasPropertiesPanel() const override { return true; }

  std::string objectName(const int index) const override { return m_skills->skill(index)->name(); }
  int getCount() const override { return m_skills->count(); }

  [[nodiscard]] std::string tabName() const override { return tr("Skills"); }
  [[nodiscard]] std::optional<UndoRecord> undoRecord() const override;

  bool isReady() const override { return !!Database::instance()->skills; }
  bool isInitialized() const override { return m_skills; }
  void initialize() override {
    m_skills = &Database::instance()->skills.value();

    selectSkill(m_skills->skill(1));
  }

private:
  void selectSkill(Skill* skill);
  void drawGeneralSettings();
  void drawMessage();
  void drawRequiredWeapon();

  Skills* m_skills{};
  Skill* m_selectedSkill{};
  RecordListBox m_skillList{trNOOP("Skills"), "##orpg_skills_list"};
  EffectsEditor m_effectsEditor;
  std::vector<std::string> m_messageTemplates{"casts %1!", "does %1!", "uses %1"};
  std::optional<AnimationPicker> m_animationPicker;
  std::optional<CheckeredCompositeTexture> m_iconButtonTexture;
  std::optional<IconSheet> m_itemSheet;
};