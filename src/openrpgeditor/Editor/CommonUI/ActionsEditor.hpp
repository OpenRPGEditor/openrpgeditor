#pragma once

#include "Database/CommonEvents.hpp"
#include "Database/Enemies.hpp"
#include "Database/Skills.hpp"
#include "Database/States.hpp"
#include "Editor/CommonUI/ModalDialog.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"

#include <vector>

class Action;
struct DatabaseEditor;

struct ActionsEditor {
  void setActions(std::vector<Enemy::Action>* actions) { m_actions = actions; }
  /**
   * Draws the list in a group box of @p size, and the dialog that edits an entry.
   */
  void draw(const ImVec2& size = {-FLT_MIN, -FLT_MIN});

private:
  void drawPopup();
  ModalDialog m_dialog{"actionseditor_dialog", 70, 20, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize};
  bool m_dialogOpen{false};
  std::vector<Enemy::Action>* m_actions = nullptr;
  Enemy::Action* m_selectedAction = nullptr;
  bool m_updateTab{false};
  bool m_isNewEntry{false};
  bool m_tempEffectAssigned{false};
  Enemy::Action m_tempAction;
  Enemy::Action* m_deletingAction = nullptr;
  std::optional<StatePicker> m_statePicker;
  std::optional<SkillPicker> m_skillPicker;
  std::optional<VariableSwitchPicker> picker;
};