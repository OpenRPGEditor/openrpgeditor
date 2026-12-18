#pragma once
#include <utility>

#include "Database/Event.hpp"
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/MovementRoute/Frequency.hpp"
#include "Database/EventCommands/SetEventLocation.hpp"
#include "Database/EventCommands/SetMovementRoute.hpp"
#include "Database/EventPage.hpp"
#include "Editor/App/Undo/SnapshotHistory.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"
#include "Editor/Events/MovementRoutePreview.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

/**
 * Set Movement Route, and an event page's Autonomous Movement route. The route is edited as a copy, which OK writes to
 * the command or the page.
 */
struct Dialog_SetMovementRoute : EventCommandDialog<SetMovementRouteCommand> {
  Dialog_SetMovementRoute() = delete;
  explicit Dialog_SetMovementRoute(const std::string& name, const std::shared_ptr<SetMovementRouteCommand>& cmd = nullptr)
  : EventCommandDialog(name, cmd, "SetMovementRoute", 140, 26, ImGuiWindowFlags_NoScrollbar) {
    m_character = m_command->character;
    setRoute(m_command->route);
  }
  explicit Dialog_SetMovementRoute(const std::string& name, EventPage* page)
  : EventCommandDialog(name, nullptr, "SetMovementRoute", 140, 26, ImGuiWindowFlags_NoScrollbar) {
    setPage(page);
  }

  void setPage(EventPage* page) {
    m_page = page;
    m_isEventRoute = m_page != nullptr;
    setRoute(m_page ? m_page->moveRoute() : MovementRoute{});
  }

  /**
   * The event whose page or commands the route is in, which "This Event" means, for the preview.
   */
  void setEvent(const Event* event) { m_event = event; }

protected:
  void drawPickers() override;
  void drawContents() override;
  void drawButtonBoxAddons(ImGui::HBoxLayout& layout) override;
  void save() override;

private:
  // What undo and redo go back and forth between: the route, with copies of its steps, who it moves, the steps that
  // were selected, and the tile the preview was set to start from
  struct EditState {
    MovementRoute route;
    int character{-1};
    std::optional<Point> start;
    int selected{0};
    int selectedEnd{-1};
  };

  // Starts editing a copy of @p route, ending in the empty step new steps are added before
  void setRoute(const MovementRoute& route);
  // Tells the route's states apart: its steps and options, who it moves, and where the preview starts
  [[nodiscard]] std::string stateKey() const;
  [[nodiscard]] EditState currentState() const;
  void restore(const EditState& state);
  // Keeps the route as it is now in the undo history, if it changed
  void recordHistory();
  void undo();
  void redo();
  void handleClipboardInteraction();
  // Who the route moves on the current map, as the preview shows them
  [[nodiscard]] MovementRoutePreview::Character previewCharacter(const Map& map) const;
  // Selects @p step as clicking it in the list does, or from what's selected to it when @p extend is set
  void selectStep(int step, bool extend);

  const Event* m_event = nullptr;
  MovementRoutePreview m_preview;
  int m_character{-1};
  int m_selected{0};
  int m_selectedEnd{0};
  // The list scrolls to the selected step at its next draw, after it's picked on the map
  bool m_scrollToSelected{false};

  EventPage* m_page = nullptr; // For event routes only
  MovementRoute m_editRoute;
  // The route being edited, m_editRoute
  MovementRoute* m_route{&m_editRoute};

  bool m_isEventRoute{false};
  std::shared_ptr<IEventDialogController> m_movementRouteDialog;
  bool m_hasFocus{false};
  bool m_isNewEntry{true};
  SnapshotHistory<EditState> m_history;
};
