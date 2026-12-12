#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ImGui {

enum class ToolBarArea {
  Top,
  Left,
  Right,
  Floating,
};

/**
 * A button on a ToolBar, like a QAction. Only @p text is needed, everything else is optional.
 */
struct ToolBarAction {
  // Identifies the action in its toolbar, defaults to the text
  std::string id;
  // Shown on the button, usually an icon
  std::string text;
  std::string toolTipTitle;
  std::string toolTip;
  std::function<void()> triggered;
  // When set, the action is disabled while this returns false
  std::function<bool()> enabled;
  // When set, the action is shown as checked while this returns true
  std::function<bool()> checked;
  // When set, the action is hidden while this returns false
  std::function<bool()> visible;
  bool separator{false};
};

/**
 * A group of actions that can be docked in one of the main window's toolbar areas or float on its own, like a QToolBar.
 * Actions can be added and removed at any time, so plugins can extend the editor's toolbars or add their own.
 */
class ToolBar {
public:
  ToolBar(std::string id, std::string title);

  const std::string& id() const { return m_id; }
  const std::string& title() const { return m_title; }

  ToolBarAction& addAction(ToolBarAction action);
  void addSeparator();
  /**
   * Removes every action @p predicate returns true for, separators that end up next to each other or at either end are
   * removed with them.
   */
  void removeActions(const std::function<bool(const ToolBarAction&)>& predicate);
  [[nodiscard]] const std::vector<ToolBarAction>& actions() const { return m_actions; }
  [[nodiscard]] bool isEmpty() const;

  [[nodiscard]] bool isVisible() const { return m_visible; }
  void setVisible(bool visible);

  [[nodiscard]] ToolBarArea area() const { return m_area; }

private:
  friend class ToolBarManager;

  std::string m_id;
  std::string m_title;
  std::vector<ToolBarAction> m_actions;
  bool m_visible{true};
  ToolBarArea m_area{ToolBarArea::Top};
  // Position in the area, lower is further left or up
  float m_order{0.f};
  ImVec2 m_floatingPos{};
  // Where the toolbar was drawn this frame, for finding where a dragged toolbar is dropped
  ImRect m_rect;
};

/**
 * Manages the toolbars along the top, left and right edges of the main viewport, like the toolbar areas of a
 * QMainWindow.
 *
 * Toolbars are moved by dragging their handle. While one is being dragged the three areas are shown as drop zones, even
 * when they're empty, and dropping it in one docks it there next to the toolbars that are already in it. Dropping it
 * anywhere else leaves it floating. Right clicking an area or a toolbar's handle shows a menu to show or hide toolbars.
 *
 * Where each toolbar is and whether it's shown is saved with ImGui's settings, toolbars that don't have a saved place go
 * to the area they were added to.
 *
 * The areas take up the viewport's work area, so they have to be drawn before anything that's laid out in it. The top
 * area is drawn by drawTopArea() and the left and right ones by drawSideAreas(), so that anything drawn between the two,
 * such as a status bar, spans the whole width like it does in a QMainWindow.
 */
class ToolBarManager {
public:
  explicit ToolBarManager(const char* id);
  ~ToolBarManager();

  ToolBarManager(const ToolBarManager&) = delete;
  ToolBarManager& operator=(const ToolBarManager&) = delete;

  /**
   * Registers the settings handler toolbars are saved with. Has to be called after the ImGui context is created and
   * before any settings are loaded.
   */
  static void registerSettingsHandler();

  ToolBar& addToolBar(ToolBarArea area, const char* id, const char* title);
  [[nodiscard]] ToolBar* toolBar(std::string_view id) const;
  [[nodiscard]] const std::vector<std::unique_ptr<ToolBar>>& toolBars() const { return m_toolBars; }

  void drawTopArea();
  /**
   * Draws the left and right areas and the floating toolbars.
   */
  void drawSideAreas();

  /**
   * Menu items to show and hide each toolbar, for a View menu.
   */
  void drawToolBarsMenu();

  /**
   * Writes where the toolbars are to the saved settings, which is done whenever ImGui's settings are saved.
   */
  void saveState() const;

private:
  struct Drag {
    ToolBar* toolBar{nullptr};
    // Where the toolbar was grabbed, relative to its top left corner
    ImVec2 grabOffset;
  };

  void drawArea(ToolBarArea area, ImGuiDir dir);
  void drawFloating(ToolBar& toolBar);
  void drawDropZones();
  void drawToolBar(ToolBar& toolBar, bool vertical);
  void drawHandle(ToolBar& toolBar, bool vertical);
  void drawContextMenu();
  void drop();
  [[nodiscard]] std::vector<ToolBar*> toolBarsIn(ToolBarArea area) const;
  [[nodiscard]] float thickness() const;
  void restoreState();

  std::string m_id;
  std::vector<std::unique_ptr<ToolBar>> m_toolBars;
  Drag m_drag;
  // The space each area has, even while it's empty, for dropping toolbars in
  ImRect m_dropZones[3];
  int m_settingsGeneration{-1};
};

} // namespace ImGui
