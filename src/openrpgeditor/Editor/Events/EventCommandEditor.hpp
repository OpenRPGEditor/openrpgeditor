#pragma once

class Event;

#include "Database/Globals.hpp"
#include "Database/TrackedVector.hpp"
#include "Editor/Events/Commands/IEventDialogController.hpp"
#include "imgui.h"

#include <list>
#include <memory>
#include <string>
#include <vector>

struct IEventCommand;
struct MainWindow;
struct EventCommandEditor {
  struct EventCommandButton {
    EventCode code;
    bool needsElipses;
    std::string override;
    bool forMV = true;
    bool forMZ = true;
  };

  struct EventCommandTab {
    std::string title;
    std::list<std::list<EventCommandButton>> buttonColumns;
  };

  EventCommandEditor()
  : m_commandDialog(nullptr) {}
  void blockSelect(int n, bool isDelete);

  // A line from a block's collapse button to the command that ends the block
  struct BlockGuide {
    float x;
    float top;
    int end;
  };
  [[nodiscard]] int blockEnd(int n) const;
  void drawBlockGuides(std::vector<BlockGuide>& guides, int n, bool hasButton, const ImVec2& buttonPos, const ImVec2& buttonSize, float rowBottom) const;
  void handleClipboardInteraction();
  static void setupTableHeader();
  static void setupTableColors();
  void handleBlockCollapse(int& n) const;
  void draw();

  /**
   * The event the commands are on, which "This Event" means in them, or none for common events and troops.
   */
  void setEvent(const Event* event) { m_event = event; }

  void setCommands(TrackedVector<std::shared_ptr<IEventCommand>>* commands) {
    m_commands = commands;
    m_selectedCommand = -1;
  }

  void setTroopId(int troopId) { m_troopId = troopId; }

private:
  static std::list<EventCommandTab> buildTabList();
  static float findLargestButtonWidth(const std::list<EventCommandTab>& tabs);
  void drawPopup();
  void drawCommandDialog();
  void drawCommandTab(const EventCommandTab& tab, const std::string&, ImVec2 size);

  bool m_isNewEntry{false};
  bool m_needsUpdate{false};
  bool m_isRequested{false};
  int m_currentTemplate{-1};
  int m_selectedCommand = {-1};
  int m_selectedEnd = -1;
  int m_hoveringCommand = -1;
  int m_hoveringEnd = -1;
  bool m_hasFocus{false};
  int m_troopId = 0;

  std::shared_ptr<IEventDialogController> m_commandDialog;
  TrackedVector<std::shared_ptr<IEventCommand>>* m_commands = nullptr;
  /**
   * Gives a new command dialog what it can't know on its own: a Show Text dialog the messages of the Show Text commands
   * in a row before the command at @p before and from the one at @p after, and a Set Movement Route dialog the event,
   * for their previews.
   */
  void setDialogContext(int before, int after);
  const Event* m_event = nullptr;

  // Defined in EventCommandDialogs.cpp, which is the only place that needs every dialog
  std::shared_ptr<IEventDialogController> CreateCommandDialog(EventCode code, std::shared_ptr<IEventCommand> cmd = nullptr);
};