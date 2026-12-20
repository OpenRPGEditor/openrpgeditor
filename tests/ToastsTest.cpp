#include "Editor/App/Toasts.hpp"
#include <chrono>

int main() {
  using namespace std::chrono_literals;
  using enum editor::Toasts::Kind;
  using enum glacier::render::InputEventType;
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  auto theme = glacier::Theme::defaultTheme();
  editor::Toasts messages;
  const auto start = editor::Toasts::Clock::now();
  auto frame = [&](auto elapsed) {
    renderer.beginFrame(renderer.window(), theme, start + elapsed);
    messages.render(renderer, theme, {0, 0, 640, 480});
    renderer.endFrame(false);
  };
  messages.post(Success, "Saved", start);
  messages.post(Success, "Saved", start + 100ms);
  frame(250ms);
  if (messages.size() != 1 || renderer.drawList().vertices.empty())
    return 1;
  messages.handle({.type = MouseMove, .x = 418, .y = 414});
  frame(5s);
  if (messages.size() != 1)
    return 2;
  messages.handle({.type = MouseLeave});
  frame(9s);
  if (messages.size() != 0)
    return 3;
  for (int i = 0; i < 8; ++i)
    messages.post(Info, std::to_string(i), start + 10s);
  frame(11s);
  if (messages.size() != 5)
    return 4;
  if (messages.handle({.type = MouseDown, .x = 1, .y = 1, .button = 1}))
    return 5;
  if (!messages.handle({.type = MouseDown, .x = 598, .y = 405, .button = 1}))
    return 6;
  if (!messages.handle({.type = MouseUp, .x = 598, .y = 405, .button = 1}) || messages.size() != 4)
    return 7;
  theme.metrics.transitionMs = 0;
  frame(14s);
  if (messages.size())
    return 8;
  messages.post(Warning, "A title\nA long sentence followed by a long path /folder/folder/folder/folder/folder/folder/file", start + 15s);
  messages.post(Error, "Error", start + 15s);
  frame(15s);
  if (renderer.drawList().vertices.empty())
    return 9;
  return 0;
}
