#pragma once

#include "Editor/CommonUI/VariableSwitchPicker.hpp"

#include <optional>

/**
 * The Operand group of the event command dialogs, a constant or the value of a variable. Modelled on the MV editor's
 * Group_Operand.
 */
class OperandGroup {
public:
  enum class Type {
    Constant,
    Variable,
  };

  explicit OperandGroup(int minimum = 1, int maximum = 9999);

  void setup(Type type, int value);
  /**
   * Shorthand for the commands that store the type as their own enum, which all share this order.
   */
  template <typename T>
  void setup(T type, const int value) {
    setup(static_cast<Type>(type), value);
  }

  /**
   * The Type as an int, like the commands store it.
   */
  [[nodiscard]] int type() const { return m_type; }
  [[nodiscard]] int value() const { return m_type == static_cast<int>(Type::Constant) ? m_constant : m_variable; }

  void draw();

private:
  int m_minimum;
  int m_maximum;
  int m_type{0};
  int m_constant;
  int m_variable{1};
  std::optional<VariableSwitchPicker> m_variablePicker;
};
