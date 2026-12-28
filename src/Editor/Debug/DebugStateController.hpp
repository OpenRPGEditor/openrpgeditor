#ifndef ORE_DEBUG_STATE_CONTROLLER_HPP
#define ORE_DEBUG_STATE_CONTROLLER_HPP

#include <chrono>

namespace editor::debug {
class DebugStateController {
public:
  using Clock = std::chrono::steady_clock;
  using Time = Clock::time_point;
  using Seconds = std::chrono::duration<double>;

  [[nodiscard]] bool setLive(bool live) {
    if (live == m_live) {
      return false;
    }

    m_live = live;
    m_pending = false;
    return true;
  }

  [[nodiscard]] bool live() const {
    return m_live;
  }

  [[nodiscard]] bool pending() const {
    return m_pending;
  }

  [[nodiscard]] bool request(Time now) {
    if (!m_live || m_pending) {
      return false;
    }

    m_requested = now;
    m_pending = true;
    return true;
  }

  void received(Time now) {
    m_pending = false;
    m_captured = now;
  }

  [[nodiscard]] Seconds age(Time now) const {
    return now - m_captured;
  }

  [[nodiscard]] bool refreshDue(Time now, bool automatic, Seconds interval) {
    const auto elapsed = now - m_requested;
    if (m_pending && elapsed >= REQUEST_TIMEOUT) {
      m_pending = false;
    }

    return m_live && !m_pending && automatic && elapsed >= interval;
  }

private:
  static constexpr std::chrono::seconds REQUEST_TIMEOUT{10};
  Time m_requested;
  Time m_captured;
  bool m_live{};
  bool m_pending{};
};
} // namespace editor::debug

#endif
