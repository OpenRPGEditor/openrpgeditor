#pragma once

#include <string>

/**
 * The Operation group of the event command dialogs, a choice between two opposite operations such as increasing or
 * decreasing a value. Modelled on the MV editor's Group_Operation.
 */
class OperationGroup {
public:
  /**
   * @p first and @p second are the operations' labels, Increase and Decrease when not given.
   */
  OperationGroup();
  OperationGroup(std::string first, std::string second);

  void setup(int operation) { m_operation = operation; }

  /**
   * 0 for the first operation and 1 for the second.
   */
  [[nodiscard]] int operation() const { return m_operation; }

  void draw();

private:
  std::string m_first;
  std::string m_second;
  int m_operation{0};
};
