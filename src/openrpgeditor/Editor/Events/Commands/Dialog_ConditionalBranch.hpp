#pragma once
#include "Database/EventCommands/ConditionalBranch.hpp"
#include "Database/EventCommands/End.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Editor/Database/GameObjectBox.hpp"
#include "Editor/Database/TroopMemberBox.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/TextEditor.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

#include <optional>

struct Dialog_ConditionalBranch : EventCommandDialog<ConditionalBranchCommand> {
  Dialog_ConditionalBranch() = delete;
  explicit Dialog_ConditionalBranch(const std::string& name, const std::shared_ptr<ConditionalBranchCommand>& cmd = nullptr, int troopId = 0);

  [[nodiscard]] bool wantsElseBranch() const override { return m_elseBranch; }
  void setElseBranchEnabled(const bool enabled) override { m_elseBranch = enabled; }
  std::vector<std::shared_ptr<IEventCommand>> getBatchCommands(std::vector<std::shared_ptr<IEventCommand>>& list) override {
    std::vector<std::shared_ptr<IEventCommand>> eventCommands;
    std::shared_ptr<IEventCommand> sharedCommand = getCommand();
    eventCommands.push_back(sharedCommand);

    eventCommands.back()->setIndent(getParentIndent().value());
    eventCommands.insert(eventCommands.end(), list.begin(), list.end());
    if (m_elseBranch) {
      eventCommands.push_back(std::make_shared<ElseCommand>());
      eventCommands.back()->setIndent(getParentIndent().value());
      eventCommands.push_back(std::make_shared<EventDummy>());
      eventCommands.back()->setIndent(getParentIndent().value() + 1);
    }
    eventCommands.push_back(std::make_shared<EndCommand>());
    eventCommands.back()->setIndent(getParentIndent().value());
    return eventCommands;
  };
  std::vector<std::shared_ptr<IEventCommand>> getBatchCommands() override {
    std::vector<std::shared_ptr<IEventCommand>> eventCommands;
    const std::shared_ptr<IEventCommand> sharedCommand = getCommand();
    eventCommands.push_back(sharedCommand);

    eventCommands.back()->setIndent(getParentIndent().value());
    eventCommands.push_back(std::make_shared<EventDummy>());
    eventCommands.back()->setIndent(getParentIndent().value() + 1);
    if (m_elseBranch) {
      eventCommands.push_back(std::make_shared<ElseCommand>());
      eventCommands.back()->setIndent(getParentIndent().value());
      eventCommands.push_back(std::make_shared<EventDummy>());
      eventCommands.back()->setIndent(getParentIndent().value() + 1);
    }
    eventCommands.push_back(std::make_shared<EndCommand>());
    eventCommands.back()->setIndent(getParentIndent().value());
    return eventCommands;
  };

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  // Which of the switch and variable buttons the picker is for
  enum class PickerTarget { Switch, Variable, OtherVariable };

  void drawDataTab();
  void drawActorTab();
  void drawEntityTab();
  void drawMiscTab();
  // A tab, selected to begin with if @p tab is the condition's
  bool beginTab(const char* label, int tab);
  void endTab();

  int m_troopId = 0;
  // The condition's tab, selected for the first frames the dialog is open
  int m_selectedTab{0};
  int m_selectingTabFrames{2};
  int m_conditionType{0};
  int m_switchId{1};
  int m_switchValue{0};
  int m_variableId{1};
  int m_variableValue{0};
  int m_variableSubSource{0};
  int m_subConstant{0};
  int m_subVariableId{1};
  std::string m_selfSw{"A"};
  int m_selfSwValue{0};
  int m_timerMin{0};
  int m_timerSec{0};
  int m_timerOperation{0};
  GameObjectBox<ActorPicker> m_actorBox;
  int m_actorSubSelection{0};
  std::string m_actorSelectionNameInput;
  GameObjectBox<ClassPicker> m_actorClassBox;
  GameObjectBox<SkillPicker> m_actorSkillBox;
  GameObjectBox<WeaponPicker> m_actorWeaponBox;
  GameObjectBox<ArmorPicker> m_actorArmorBox;
  GameObjectBox<StatePicker> m_actorStateBox;
  TroopMemberBox m_enemyBox{false};
  int m_enemySubSelection{0};
  GameObjectBox<StatePicker> m_enemyStateBox;
  int m_characterSelection{-1};
  int m_characterDirection{static_cast<int>(Direction::Down)};
  int m_vehicleSelection{0};
  int m_goldOperation{0};
  int m_goldSelection{0};
  GameObjectBox<ItemPicker> m_itemBox;
  GameObjectBox<WeaponPicker> m_weaponBox;
  bool m_weaponInclude{false};
  GameObjectBox<ArmorPicker> m_armorBox;
  bool m_armorInclude{false};
  int m_buttonSelection{0};
  TextEditor m_script;
  bool m_elseBranch{false};
  PickerTarget m_pickerTarget{PickerTarget::Switch};
  std::optional<VariableSwitchPicker> m_variablePicker;
};
