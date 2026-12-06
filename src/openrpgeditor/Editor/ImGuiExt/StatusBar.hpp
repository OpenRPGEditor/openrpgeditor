#pragma once

#include <imgui.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ImGui {

/**
 * A status bar along the bottom of the main viewport, like a QStatusBar.
 *
 * Normal widgets are drawn from the left and are hidden while a temporary message is shown, permanent widgets are drawn
 * on the right and are always shown. A widget is a function that draws it, so anything can be put in the status bar. It's
 * passed the width the layout gives it, which is 0 for widgets without a stretch.
 *
 * The status bar is a horizontal layout, so the items a widget draws are already put next to each other. Widgets mustn't
 * call SameLine(), which breaks the layout. A widget with a @p visible function is left out, along with the separator
 * next to it, while that returns false.
 *
 * The status bar takes its space out of the viewport's work area, so it has to be drawn before anything that's laid out
 * in it.
 */
class StatusBar {
public:
  explicit StatusBar(const char* id);

  StatusBar(const StatusBar&) = delete;
  StatusBar& operator=(const StatusBar&) = delete;

  /**
   * Shows @p message in place of the normal widgets for @p timeout seconds, or until it's replaced or cleared when
   * @p timeout is 0.
   */
  void showMessage(std::string message, float timeout = 0.f);
  void clearMessage();
  [[nodiscard]] const std::string& currentMessage() const { return m_message; }

  /**
   * Adds a widget on the left. A widget with a @p stretch takes up the space that's left over, shared with the other
   * stretched widgets by their stretch.
   */
  void addWidget(const char* id, std::function<void(float width)> draw, float stretch = 0.f, std::function<bool()> visible = {});
  /**
   * Adds a widget on the right, after the permanent widgets that are already there.
   */
  void addPermanentWidget(const char* id, std::function<void(float width)> draw, std::function<bool()> visible = {});
  void removeWidget(std::string_view id);

  [[nodiscard]] bool isVisible() const { return m_visible; }
  void setVisible(bool visible) { m_visible = visible; }

  void draw();

private:
  struct Widget {
    std::string id;
    std::function<void(float width)> draw;
    float stretch{0.f};
    bool permanent{false};
    std::function<bool()> visible;

    [[nodiscard]] bool isVisible() const { return !visible || visible(); }
  };

  std::string m_id;
  std::vector<Widget> m_widgets;
  std::string m_message;
  // When the message is cleared, a negative time never clears it
  double m_messageExpires{-1.0};
  bool m_visible{true};
};

} // namespace ImGui
