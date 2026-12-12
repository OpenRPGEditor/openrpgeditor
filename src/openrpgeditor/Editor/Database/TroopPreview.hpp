#pragma once

#include "Database/Troop.hpp"
#include "Editor/Graphics/Image.hpp"

#include <imgui.h>

#include <optional>
#include <string>

/**
 * A troop as it looks in battle: its enemies over the battlebacks, on the game's screen. Clicking an enemy selects it,
 * dragging it moves it, and right clicking it can have it appear halfway or take it out of the troop.
 */
class TroopPreview {
public:
  void draw(Troop& troop, const ImVec2& size);

  [[nodiscard]] int selectedMember() const { return m_selected; }
  void setSelectedMember(const int index) { m_selected = index; }

  // The battlebacks it's shown over, which are the editor's choice rather than the troop's
  [[nodiscard]] const std::string& battleback1() const { return m_battleback1; }
  [[nodiscard]] const std::string& battleback2() const { return m_battleback2; }
  void setBattlebacks(const std::string& battleback1, const std::string& battleback2);

  // The enemy's image, as it's shown in battle: from the side view's folder when battles are in side view, and tinted
  static std::optional<Image> enemyImage(int enemyId);
  // The size of the enemy's image, or a stand in's for an enemy with none
  static ImVec2 enemySize(int enemyId);

private:
  // The member under a point on the game's screen, the one drawn last, on top, first
  [[nodiscard]] int memberAt(const Troop& troop, const ImVec2& point) const;

  int m_selected{-1};
  int m_dragging{-1};
  ImVec2 m_dragOffset;
  int m_menuMember{-1};
  std::string m_battleback1;
  std::string m_battleback2;
  std::optional<Image> m_battlebackImage1;
  std::optional<Image> m_battlebackImage2;
};
