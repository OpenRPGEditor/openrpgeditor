#pragma once

#include "Database/Trait.hpp"
#include "Editor/CommonUI/ModalDialog.hpp"
#include "Editor/CommonUI/ObjectPicker.hpp"

#include <vector>

class State;
class Skill;

class TraitsEditor final {
public:
  void setTraits(std::vector<Trait>* traits) { m_traits = traits; }
  /**
   * Draws the list in a group box of @p size, and the dialog that edits an entry.
   */
  void draw(const ImVec2& size = {-FLT_MIN, -FLT_MIN});
  void drawRadioButton(TraitCode code, int dataId, double initialValue) const;

private:
  void drawPopup();
  ModalDialog m_dialog{"traitseditor_dialog", 70, 20, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize};
  bool m_dialogOpen{false};
  std::vector<Trait>* m_traits = nullptr;
  Trait* m_selectedTrait = nullptr;
  bool m_updateTab{false};
  bool m_isNewEntry{false};
  bool m_tempTraitAssigned{false};
  Trait m_tempTrait;
  Trait* m_deletingTrait = nullptr;
  std::optional<StatePicker> m_statePicker;
  std::optional<SkillPicker> m_skillPicker;
};