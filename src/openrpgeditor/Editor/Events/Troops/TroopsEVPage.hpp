#pragma once
#include "Database/Troop.hpp"
#include "Editor/Events/EventCommandEditor.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"

#include <optional>

/**
 * One of a troop's battle event pages: when it runs (its conditions and span) above its commands. The page is found by
 * its index each frame, as the troop's pages move when pages are added, deleted, pasted or undone.
 */
class TroopsEVPage {
public:
  void draw(Troop& troop, int index);

private:
  void drawPickers(Troop::Page& page);
  void drawConditions(const Troop& troop, Troop::Page& page);

  EventCommandEditor m_commandEditor;
  const void* m_boundCommands{nullptr};
  std::optional<ActorPicker> m_actorPicker;
  std::optional<VariableSwitchPicker> m_switchPicker;
};
