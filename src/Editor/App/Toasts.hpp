#pragma once

#include "glacier/render/Renderer.hpp"

#include <deque>

namespace editor {
class Toasts {
public:
  enum class Kind { Info, Success, Warning, Error };
  using Clock = glacier::FrameClock;
  void post(Kind kind, std::string message, Clock::time_point now = Clock::now());
  bool handle(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme, glacier::Rect area);
  [[nodiscard]] size_t size() const noexcept { return m_messages.size(); }

private:
  struct Message {
    Kind kind;
    std::string text;
    Clock::time_point start;
    Clock::time_point last;
    glacier::Rect bounds{};
    glacier::Rect close{};
    bool pressed = false;
  };
  std::deque<Message> m_messages;
  glacier::Vec2 m_pointer{-1, -1};
  bool m_capture = false;
};
} // namespace editor
