#pragma once

#include <chrono>
#include <cstdint>

namespace editor {
class PreviewClock {
public:
  using Clock = std::chrono::steady_clock;
  using Tick = std::chrono::duration<std::int64_t, std::ratio<1, 60>>;

  void reset(Clock::time_point now) {
    m_start = now;
    m_frame = 0;
  }

  template <typename Step>
  void advance(Clock::time_point now, Step step) {
    const auto target = std::chrono::duration_cast<Tick>(now - m_start).count();
    while (m_frame < target) {
      ++m_frame;
      step();
    }
  }

  [[nodiscard]] std::int64_t frame() const {
    return m_frame;
  }

private:
  Clock::time_point m_start = Clock::now();
  std::int64_t m_frame = 0;
};
} // namespace editor
