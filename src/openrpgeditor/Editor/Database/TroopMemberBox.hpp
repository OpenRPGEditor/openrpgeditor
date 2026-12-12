#pragma once

/**
 * A combo box choosing one of a troop's members, optionally with the entire troop as the first choice. Modelled on the
 * MV editor's ObjTroopMemberBox, which TargetEnemyBox uses for the event commands' Enemy group.
 *
 * Members are indexed from 0 and the entire troop is -1, the same as the commands store them. Like the other boxes it
 * shows nothing while disabled.
 */
class TroopMemberBox {
public:
  explicit TroopMemberBox(bool includeEntireTroop = true);

  /**
   * The troop whose members are shown, the troop the event belongs to.
   */
  void setTroopId(const int troopId) { m_troopId = troopId; }

  void setup(const int member) { m_member = member; }
  [[nodiscard]] int member() const { return m_member; }

  /**
   * Draws the box @p width wide. Returns true when another member was chosen.
   */
  bool draw(float width = -1.f);

private:
  static constexpr int MaxMembers = 8;

  bool m_includeEntireTroop;
  int m_troopId{0};
  int m_member{0};
};
