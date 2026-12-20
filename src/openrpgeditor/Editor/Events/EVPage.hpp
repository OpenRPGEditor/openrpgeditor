#pragma once
#include "Editor/Widgets/CharacterPicker.hpp"
#include "Editor/Events/EventCommandEditor.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Events/EventEditor.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Graphics/CheckeredCompositeTexture.hpp"

#include "Database/EventPage.hpp"
#include "Editor/Events/Commands/Dialog_SetMovementRoute.hpp"

struct EventEditor;
struct Actor;
struct Item;
struct ImGuiTabItem;

class EVPage final {
public:
  /* Returns true when closed, closing is the equivalent of deleting */
  std::tuple<bool, bool> draw(bool canDelete, int index);

  void clearPage() const;

  void setPage(EventPage* page) {
    m_page = page;
    m_commandEditor.setCommands(&m_page->list());
  }

  void setParent(EventEditor* parent) { m_parent = parent; }
  ImGuiTabItem* tabItem() const { return m_tabItem; }
  int layoutIndex() const { return m_layoutIndex; }

  explicit EVPage(EventPage* page);
  void select() { m_selected = m_selectedDirty = true; }
  bool isSelected() const { return m_selected; }

private:
  EventPage* m_page{};
  bool m_selected{};
  bool m_selectedDirty{};
  friend class EventEditor;

  void drawPickers();
  void drawSettings();
  void drawConditions();
  void drawImage();
  void drawAutonomousMovement(float width);
  void drawOptions();
  void drawPriorityAndTrigger(float width);

  enum VariableSwitchSelection {
    Variable,
    Switch1,
    Switch2,
  };

  EventEditor* m_parent = nullptr;
  char m_pageNameBuf[4096]{};
  EventCommandEditor m_commandEditor;
  CharacterSheet m_characterSheet;
  std::optional<Dialog_SetMovementRoute> m_routeDialog;
  VariableSwitchSelection m_variableSwitchSelection{Variable};
  std::optional<VariableSwitchPicker> m_variableSwitchPicker;
  std::optional<ActorPicker> m_actorPicker;
  std::optional<ItemPicker> m_itemPicker;
  CharacterPicker m_characterPicker{CharacterPicker::PickerMode::PatternAndDirection, true};
  std::optional<CheckeredCompositeTexture> m_actorButton;
  ImGuiTabItem* m_tabItem = nullptr;
  int m_layoutIndex = 0;

  int m_uid;
  static int mNextID;
};
