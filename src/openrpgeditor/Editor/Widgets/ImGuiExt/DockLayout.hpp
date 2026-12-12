#pragma once

#include <imgui.h>

#include <string>
#include <vector>

namespace ImGui {

enum class DockArea {
  Left,
  Right,
  Top,
  Bottom,
  Center,
};

/**
 * Qt style dock management for a dock space, modelled on how QMainWindow keeps track of its QDockWidgets.
 *
 * Docks are identified by their window name, and only the part ImGui builds the window's ID from matters, so "###maps"
 * is enough for a window named "Maps###maps". Each dock is given a default place with addDockWidget(),
 * splitDockWidget() or tabifyDockWidget(), which is only used when the dock doesn't have a place yet:
 *
 * - A dock that has a place keeps it, whether it's from this session or from the saved settings. Closing a dock leaves
 *   its place in the layout like hiding a QDockWidget does and it goes back there when it's opened again, even if it
 *   was never opened in this session.
 * - A dock that has never been placed, such as one that's new in this version, goes to its default place instead of
 *   floating, like QMainWindow::restoreDockWidget() falling back to addDockWidget().
 *
 * Once setCentralWidget() pins one of the central docks there, the central area works like QMainWindow's central
 * widget. Only docks added to DockArea::Center can be docked there, where they're tabs of each other, and they can't be
 * docked anywhere else. The other docks can be docked around it but not into it or splitting it.
 *
 * The layout's version is saved along with ImGui's settings. Like QMainWindow::restoreState(), a saved layout from a
 * different version isn't used and the docks are put in their default places instead, so the version should be bumped
 * whenever the default layout changes in a way old layouts can't be used with.
 */
class DockLayout {
public:
  DockLayout(const char* id, int version);

  DockLayout(const DockLayout&) = delete;
  DockLayout& operator=(const DockLayout&) = delete;

  /**
   * Registers the settings handler the layout versions are saved with. Has to be called after the ImGui context is
   * created and before any settings are loaded.
   */
  static void registerSettingsHandler();

  /**
   * Puts @p name in @p area by default, taking up @p size of the space next to the central area. Docks added to an
   * area that already has docks in it are stacked with them. @p size is ignored for the central area, docks added there
   * become tabs of it.
   */
  void addDockWidget(DockArea area, const char* name, float size = .25f);

  /**
   * Pins @p name, which has to be added to DockArea::Center first, to the central area and reserves the central area
   * for the central docks. It's put back there if it's been docked anywhere else, such as in a layout from before it
   * was pinned.
   */
  void setCentralWidget(const char* name);

  /**
   * Puts @p second next to @p first by default, splitting the space @p first takes up and giving @p size of it to
   * @p second on the @p direction side.
   */
  void splitDockWidget(const char* first, const char* second, ImGuiDir direction, float size = .5f);

  /**
   * Puts @p second in a tab next to @p first by default.
   */
  void tabifyDockWidget(const char* first, const char* second);

  /**
   * Submits the dock space in the current window, putting any dock that doesn't have a place yet in its default place.
   * Has to be called every frame before any of the docks are submitted. With @p windowClass only windows of that class
   * can be docked in it.
   */
  void dockSpace(const ImVec2& size = {}, ImGuiDockNodeFlags flags = ImGuiDockNodeFlags_None, const ImGuiWindowClass* windowClass = nullptr);

private:
  struct Dock {
    std::string name;
    ImGuiID windowId;
    DockArea area;
    // When set the dock is placed relative to this one, in a tab if direction is ImGuiDir_None
    ImGuiID relativeTo{0};
    ImGuiDir direction{ImGuiDir_None};
    float size;
  };

  void restoreState(ImGuiID root);
  void updateCentralArea(ImGuiID root) const;
  void place(const Dock& dock, ImGuiID root) const;

  std::string m_id;
  int m_version;
  std::vector<Dock> m_docks;
  // Docks in the central area only dock with each other
  ImGuiWindowClass m_centralClass;
  ImGuiID m_centralWidget{0};
  // Settings are checked against the version again whenever they've been loaded since the last check
  int m_settingsGeneration{-1};
};

} // namespace ImGui
