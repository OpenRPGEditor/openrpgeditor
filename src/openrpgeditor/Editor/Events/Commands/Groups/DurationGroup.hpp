#pragma once

#include <string>

/**
 * The Duration group of the event command dialogs, a duration with an optional Wait for Completion check box.
 * Modelled on the MV editor's Group_Duration.
 */
class DurationGroup {
public:
  /**
   * @p format is the spin box's format, which shows the unit. The check box is only shown when @p hasWait is set.
   */
  explicit DurationGroup(bool hasWait = true, int maximum = 999);
  DurationGroup(bool hasWait, int maximum, std::string format);

  void setup(const int duration, const bool waitForCompletion = true) {
    m_duration = duration;
    m_waitForCompletion = waitForCompletion;
  }

  [[nodiscard]] int duration() const { return m_duration; }
  [[nodiscard]] bool waitForCompletion() const { return m_waitForCompletion; }

  void draw();

private:
  bool m_hasWait;
  int m_maximum;
  std::string m_format;
  int m_duration{60};
  bool m_waitForCompletion{true};
};
