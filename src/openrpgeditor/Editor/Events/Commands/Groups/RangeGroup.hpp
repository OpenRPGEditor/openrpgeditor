#pragma once

#include "Editor/Widgets/VariableSwitchPicker.hpp"

#include <optional>
#include <string>

/**
 * The Switch or Variable group of Control Switches and Control Variables: a single switch or variable, chosen from a
 * list, or a range of them by ID.
 */
class RangeGroup {
public:
  RangeGroup(std::string title, VariableSwitchPicker::Type type)
  : m_title(std::move(title))
  , m_type(type) {}

  // A command for a single one has the same start and end
  void setup(int start, int end);
  [[nodiscard]] int start() const { return m_isRange ? m_rangeStart : m_single; }
  [[nodiscard]] int end() const { return m_isRange ? m_rangeEnd : m_single; }

  // Drawn before the dialog's contents
  void drawPicker();
  void draw();

private:
  std::string m_title;
  VariableSwitchPicker::Type m_type;
  int m_isRange{0};
  int m_single{1};
  int m_rangeStart{1};
  int m_rangeEnd{1};
  std::optional<VariableSwitchPicker> m_picker;
};
