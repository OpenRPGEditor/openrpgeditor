#pragma once

#include "Editor/CommonUI/EventTilePicker.hpp"
#include "Editor/CommonUI/GameObjectBox.hpp"

#include <optional>

/**
 * The Location group of the commands that move the player, a vehicle or an event: a location given directly, read from
 * variables or, for events, swapped with another event. Modelled on the MV editor's Group_Location.
 */
class LocationGroup {
public:
  enum class Type {
    Direct,
    Variable,
    Exchange,
  };

  /**
   * Without @p needMapSelection the location is always on the current map. @p needExchange offers exchanging places
   * with another event of the current map.
   */
  LocationGroup(bool needMapSelection, bool needExchange);

  /**
   * @p mapId, @p x and @p y are the location when @p type is Direct, otherwise the IDs of the variables holding it.
   * When exchanging, @p x is the other event's ID.
   */
  void setup(int type, int mapId, int x, int y);

  [[nodiscard]] int type() const { return m_type; }
  [[nodiscard]] int mapId() const;
  [[nodiscard]] int x() const;
  [[nodiscard]] int y() const;

  void draw();

private:
  bool m_needMapSelection;
  bool m_needExchange;
  int m_type{0};
  int m_mapId{0};
  int m_x{0};
  int m_y{0};
  int m_otherEvent{0};
  GameVariableBox m_mapIdVariableBox;
  GameVariableBox m_xVariableBox;
  GameVariableBox m_yVariableBox;
  std::optional<EventTilePicker> m_tilePicker;
};
