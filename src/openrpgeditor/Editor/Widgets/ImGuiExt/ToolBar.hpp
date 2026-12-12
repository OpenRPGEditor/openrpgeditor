#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <functional>
#include <memory>
#include <optional>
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
 * Something a toolbar button does, like a QAction. Actions are registered with a ToolBarManager, and toolbars list them
 * by ID, so any action can go on any toolbar. Only @p text is needed, everything else is optional.
 */
struct ToolBarAction {
  /**
   * Identifies the action, and where it is in saved toolbar layouts, so it should stay the same between versions.
   * Defaults to the text. Can't contain a comma.
   */
  std::string id;
  // What the toolbar editor lists it under, such as "File" or "Plugins"
  std::string category;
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

  // The name the toolbar editor shows
  [[nodiscard]] const std::string& displayName() const { return toolTipTitle.empty() ? id : toolTipTitle; }
};

class ToolBarManager;

/**
 * A group of buttons that can be docked in one of the main window's toolbar areas or float on its own, like a
 * QToolBar.
 *
 * A toolbar is a list of action IDs and separators. The list it's set up with is its default; the user can change it
 * in the toolbar editor, and their list is saved and used in its place until it's reset. An ID whose action isn't
 * registered, such as one of a plugin that isn't loaded, keeps its place but isn't drawn.
 */
class ToolBar {
public:
  // Stands for a separator in a toolbar's items
  static constexpr std::string_view Separator = "|";

  ToolBar(ToolBarManager& manager, std::string id, std::string title);

  const std::string& id() const { return m_id; }
  const std::string& title() const { return m_title; }
  void setTitle(std::string title);

  /**
   * Registers @p action with the manager and adds it to the end of this toolbar's default items, unless it's there
   * already.
   */
  ToolBarAction& addAction(ToolBarAction action);
  // Adds an action registered with the manager, by ID, to the end of the default items
  void addAction(std::string_view id);
  void addSeparator();

  // The action IDs and separators shown, in order
  [[nodiscard]] const std::vector<std::string>& items() const { return m_customItems ? *m_customItems : m_defaultItems; }
  [[nodiscard]] const std::vector<std::string>& defaultItems() const { return m_defaultItems; }
  // Replaces the default items with the user's
  void setItems(std::vector<std::string> items);
  // Goes back to the default items
  void resetItems();
  [[nodiscard]] bool hasCustomItems() const { return m_customItems.has_value(); }

  // A toolbar the user made in the toolbar editor, rather than one the editor sets up
  [[nodiscard]] bool isUserToolBar() const { return m_userToolBar; }

  // Whether it has no action that can be drawn
  [[nodiscard]] bool isEmpty() const;

  [[nodiscard]] bool isVisible() const { return m_visible; }
  void setVisible(bool visible);

  [[nodiscard]] ToolBarArea area() const { return m_area; }

private:
  friend class ToolBarManager;

  ToolBarManager& m_manager;
  std::string m_id;
  std::string m_title;
  std::vector<std::string> m_defaultItems;
  std::optional<std::vector<std::string>> m_customItems;
  bool m_userToolBar{false};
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

  // The manager with this ID, such as "MainWindow", if there is one
  [[nodiscard]] static ToolBarManager* find(std::string_view id);

  ToolBar& addToolBar(ToolBarArea area, const char* id, const char* title);
  [[nodiscard]] ToolBar* toolBar(std::string_view id) const;
  [[nodiscard]] const std::vector<std::unique_ptr<ToolBar>>& toolBars() const { return m_toolBars; }
  /**
   * Adds a toolbar of the user's, from the toolbar editor, floating near the middle of the screen. It's saved and
   * restored with the rest.
   */
  ToolBar& addUserToolBar(std::string title);
  // Removes a toolbar of the user's
  void removeUserToolBar(std::string_view id);

  /**
   * Registers an action, so toolbars can show it. Registering an ID again replaces the action, keeping its place in
   * every toolbar.
   */
  ToolBarAction& registerAction(ToolBarAction action);
  // Unregisters every action @p predicate returns true for. Toolbars keep their places, for if they're registered again.
  void removeActions(const std::function<bool(const ToolBarAction&)>& predicate);
  [[nodiscard]] const ToolBarAction* action(std::string_view id) const;
  [[nodiscard]] const std::vector<ToolBarAction>& actions() const { return m_actions; }
  /**
   * What a toolbar draws: its items whose actions are registered and visible, without separators next to each other or
   * at either end. A null stands for a separator.
   */
  [[nodiscard]] std::vector<const ToolBarAction*> shownActions(const ToolBar& toolBar) const;

  void drawTopArea();
  /**
   * Draws the left and right areas and the floating toolbars.
   */
  void drawSideAreas();

  /**
   * Menu items to show and hide each toolbar, for a View menu and the toolbars' context menu, and Customize Toolbars if
   * there's a toolbar editor to open.
   */
  void drawToolBarsMenu();
  // The menu item that opens the toolbar editor, and what it does
  void setCustomizeHandler(std::string label, std::function<void()> customize) {
    m_customizeLabel = std::move(label);
    m_customize = std::move(customize);
  }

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

  ToolBar& addToolBarAt(ToolBarArea area, std::string id, std::string title);

  std::string m_id;
  std::vector<std::unique_ptr<ToolBar>> m_toolBars;
  std::vector<ToolBarAction> m_actions;
  int m_nextUserToolBar{1};
  std::string m_customizeLabel;
  std::function<void()> m_customize;
  Drag m_drag;
  // The space each area has, even while it's empty, for dropping toolbars in
  ImRect m_dropZones[3];
  int m_settingsGeneration{-1};
};

} // namespace ImGui
