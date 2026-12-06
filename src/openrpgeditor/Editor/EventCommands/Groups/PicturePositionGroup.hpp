#pragma once

#include "Editor/CommonUI/GameObjectBox.hpp"

#include <string>

/**
 * The Position group of Show Picture and Move Picture: the picture's origin and its position, either given directly or
 * read from two variables. Modelled on the MV editor's Group_PicturePosition.
 */
class PicturePositionGroup {
public:
  enum class Type {
    Direct,
    Variable,
  };

  explicit PicturePositionGroup(std::string title = trNOOP("Position"));

  /**
   * @p x and @p y are the position when @p type is Direct, otherwise the IDs of the variables holding it.
   */
  void setup(int origin, int type, int x, int y);

  [[nodiscard]] int origin() const { return m_origin; }
  [[nodiscard]] int type() const { return m_type; }
  [[nodiscard]] int x() const { return m_type == static_cast<int>(Type::Direct) ? m_x : m_xVariableBox.id(); }
  [[nodiscard]] int y() const { return m_type == static_cast<int>(Type::Direct) ? m_y : m_yVariableBox.id(); }

  void draw(float width = -1.f);

private:
  std::string m_title;
  int m_origin{0};
  int m_type{0};
  int m_x{0};
  int m_y{0};
  GameVariableBox m_xVariableBox;
  GameVariableBox m_yVariableBox;
};
