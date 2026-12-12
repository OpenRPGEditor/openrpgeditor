#include "Editor/Widgets/ImGuiExt/ToolBar.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <algorithm>
#include <cstdio>
#include <format>
#include <map>
#include <utility>

namespace ImGui {
namespace {
struct SavedToolBar {
  ToolBarArea area{ToolBarArea::Top};
  float order{0.f};
  ImVec2 floatingPos{};
  bool visible{true};
  // The user's items, if they changed them
  std::optional<std::vector<std::string>> items;
  // A toolbar the user made, and its title
  bool user{false};
  std::string title;
};

std::vector<std::string> splitItems(const std::string_view text) {
  std::vector<std::string> items;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t comma = std::min(text.find(',', start), text.size());
    if (comma > start) {
      items.emplace_back(text.substr(start, comma - start));
    }
    start = comma + 1;
  }
  return items;
}

std::string joinItems(const std::vector<std::string>& items) {
  std::string text;
  for (const std::string& item : items) {
    text += (text.empty() ? "" : ",") + item;
  }
  return text;
}

// Saved toolbars by "manager/toolbar", kept for toolbars that don't exist yet so they're written back out unchanged
std::map<std::string, SavedToolBar> savedToolBars;
int settingsGeneration = 0;
// Managers that exist, their toolbars are written out as they are
std::vector<const ToolBarManager*> managers;

std::string savedName(const std::string& manager, const std::string& toolBar) { return manager + "/" + toolBar; }

void* settingsReadOpen(ImGuiContext*, ImGuiSettingsHandler*, const char* name) { return &savedToolBars[name]; }

void settingsReadLine(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
  auto* saved = static_cast<SavedToolBar*>(entry);
  int i;
  float x, y;
  if (sscanf(line, "Area=%d", &i) == 1 && i >= 0 && i <= static_cast<int>(ToolBarArea::Floating)) {
    saved->area = static_cast<ToolBarArea>(i);
  } else if (sscanf(line, "Order=%f", &x) == 1) {
    saved->order = x;
  } else if (sscanf(line, "Pos=%f,%f", &x, &y) == 2) {
    saved->floatingPos = {x, y};
  } else if (sscanf(line, "Visible=%d", &i) == 1) {
    saved->visible = i != 0;
  } else if (const std::string_view view = line; view.starts_with("Items=")) {
    saved->items = splitItems(view.substr(6));
  } else if (sscanf(line, "User=%d", &i) == 1) {
    saved->user = i != 0;
  } else if (view.starts_with("Title=")) {
    saved->title = view.substr(6);
  }
}

void settingsClearAll(ImGuiContext*, ImGuiSettingsHandler*) {
  savedToolBars.clear();
  ++settingsGeneration;
}

void settingsApplyAll(ImGuiContext*, ImGuiSettingsHandler*) { ++settingsGeneration; }

void settingsWriteAll(ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buf) {
  for (const ToolBarManager* manager : managers) {
    manager->saveState();
  }
  for (const auto& [name, saved] : savedToolBars) {
    buf->appendf("[%s][%s]\nArea=%d\nOrder=%g\nPos=%g,%g\nVisible=%d\n", handler->TypeName, name.c_str(), static_cast<int>(saved.area), saved.order, saved.floatingPos.x, saved.floatingPos.y,
                 saved.visible ? 1 : 0);
    if (saved.items) {
      buf->appendf("Items=%s\n", joinItems(*saved.items).c_str());
    }
    if (saved.user) {
      buf->appendf("User=1\nTitle=%s\n", saved.title.c_str());
    }
    buf->append("\n");
  }
}

constexpr int areaIndex(const ToolBarArea area) { return static_cast<int>(area); }
} // namespace

ToolBar::ToolBar(ToolBarManager& manager, std::string id, std::string title)
: m_manager(manager)
, m_id(std::move(id))
, m_title(std::move(title)) {}

ToolBarAction& ToolBar::addAction(ToolBarAction action) {
  ToolBarAction& registered = m_manager.registerAction(std::move(action));
  addAction(registered.id);
  return registered;
}

void ToolBar::addAction(const std::string_view id) {
  if (std::ranges::find(m_defaultItems, id) == m_defaultItems.end()) {
    m_defaultItems.emplace_back(id);
  }
}

void ToolBar::addSeparator() { m_defaultItems.emplace_back(Separator); }

// Changes go into the saved settings as they're made, so settings restored later don't take them back
void ToolBar::setItems(std::vector<std::string> items) {
  m_customItems = std::move(items);
  m_manager.saveState();
}

void ToolBar::resetItems() {
  m_customItems.reset();
  m_manager.saveState();
}

void ToolBar::setTitle(std::string title) {
  m_title = std::move(title);
  m_manager.saveState();
}

bool ToolBar::isEmpty() const { return m_manager.shownActions(*this).empty(); }

void ToolBar::setVisible(const bool visible) {
  m_visible = visible;
  m_manager.saveState();
}

ToolBarManager::ToolBarManager(const char* id)
: m_id(id) {
  managers.push_back(this);
}

ToolBarManager::~ToolBarManager() { std::erase(managers, this); }

ToolBarManager* ToolBarManager::find(const std::string_view id) {
  const auto it = std::ranges::find_if(managers, [id](const ToolBarManager* manager) { return manager->m_id == id; });
  return it == managers.end() ? nullptr : const_cast<ToolBarManager*>(*it);
}

void ToolBarManager::saveState() const {
  for (const auto& toolBar : m_toolBars) {
    savedToolBars[savedName(m_id, toolBar->id())] = {toolBar->m_area, toolBar->m_order, toolBar->m_floatingPos, toolBar->m_visible, toolBar->m_customItems, toolBar->m_userToolBar, toolBar->m_title};
  }
}

void ToolBarManager::registerSettingsHandler() {
  ImGuiSettingsHandler handler;
  handler.TypeName = "ToolBar";
  handler.TypeHash = ImHashStr(handler.TypeName);
  handler.ClearAllFn = settingsClearAll;
  handler.ReadOpenFn = settingsReadOpen;
  handler.ReadLineFn = settingsReadLine;
  handler.ApplyAllFn = settingsApplyAll;
  handler.WriteAllFn = settingsWriteAll;
  AddSettingsHandler(&handler);
}

ToolBar& ToolBarManager::addToolBar(const ToolBarArea area, const char* id, const char* title) { return addToolBarAt(area, id, title); }

ToolBar& ToolBarManager::addToolBarAt(const ToolBarArea area, std::string id, std::string title) {
  IM_ASSERT(!toolBar(id) && "Toolbar IDs have to be unique");
  auto& toolBar = *m_toolBars.emplace_back(std::make_unique<ToolBar>(*this, std::move(id), std::move(title)));
  toolBar.m_area = area;
  // New toolbars go after the ones already in the area
  for (const auto& other : m_toolBars) {
    if (other.get() != &toolBar && other->m_area == area) {
      toolBar.m_order = ImMax(toolBar.m_order, other->m_order + 1.f);
    }
  }
  if (const auto it = savedToolBars.find(savedName(m_id, toolBar.id())); it != savedToolBars.end()) {
    toolBar.m_area = it->second.area;
    toolBar.m_order = it->second.order;
    toolBar.m_floatingPos = it->second.floatingPos;
    toolBar.m_visible = it->second.visible;
    toolBar.m_customItems = it->second.items;
  }
  return toolBar;
}

ToolBar& ToolBarManager::addUserToolBar(std::string title) {
  std::string id;
  do {
    id = std::format("user{}", m_nextUserToolBar++);
  } while (toolBar(id));
  ToolBar& added = addToolBarAt(ToolBarArea::Floating, std::move(id), std::move(title));
  added.m_userToolBar = true;
  added.m_customItems.emplace();
  const ImGuiViewport* viewport = GetMainViewport();
  added.m_floatingPos = viewport->Pos + viewport->Size * .5f;
  // Saved straight away, so settings read before they're next written don't lose it
  saveState();
  MarkIniSettingsDirty();
  return added;
}

void ToolBarManager::removeUserToolBar(const std::string_view id) {
  const auto it = std::ranges::find_if(m_toolBars, [id](const auto& toolBar) { return toolBar->id() == id && toolBar->m_userToolBar; });
  if (it == m_toolBars.end()) {
    return;
  }
  if (m_drag.toolBar == it->get()) {
    m_drag = {};
  }
  savedToolBars.erase(savedName(m_id, (*it)->id()));
  m_toolBars.erase(it);
  MarkIniSettingsDirty();
}

ToolBarAction& ToolBarManager::registerAction(ToolBarAction action) {
  if (action.id.empty()) {
    action.id = action.text;
  }
  // Commas separate the items of saved layouts
  std::ranges::replace(action.id, ',', '_');
  if (const auto it = std::ranges::find(m_actions, action.id, &ToolBarAction::id); it != m_actions.end()) {
    *it = std::move(action);
    return *it;
  }
  return m_actions.emplace_back(std::move(action));
}

void ToolBarManager::removeActions(const std::function<bool(const ToolBarAction&)>& predicate) { std::erase_if(m_actions, predicate); }

const ToolBarAction* ToolBarManager::action(const std::string_view id) const {
  const auto it = std::ranges::find(m_actions, id, &ToolBarAction::id);
  return it == m_actions.end() ? nullptr : &*it;
}

std::vector<const ToolBarAction*> ToolBarManager::shownActions(const ToolBar& toolBar) const {
  // A null stands for a separator
  std::vector<const ToolBarAction*> shown;
  for (const std::string& item : toolBar.items()) {
    if (item == ToolBar::Separator) {
      if (!shown.empty() && shown.back()) {
        shown.push_back(nullptr);
      }
    } else if (const ToolBarAction* found = action(item); found && (!found->visible || found->visible())) {
      shown.push_back(found);
    }
  }
  if (!shown.empty() && !shown.back()) {
    shown.pop_back();
  }
  return shown;
}

ToolBar* ToolBarManager::toolBar(const std::string_view id) const {
  const auto it = std::ranges::find(m_toolBars, id, [](const auto& toolBar) -> std::string_view { return toolBar->id(); });
  return it != m_toolBars.end() ? it->get() : nullptr;
}

std::vector<ToolBar*> ToolBarManager::toolBarsIn(const ToolBarArea area) const {
  std::vector<ToolBar*> toolBars;
  for (const auto& toolBar : m_toolBars) {
    if (toolBar->m_area == area && toolBar->m_visible && !toolBar->isEmpty()) {
      toolBars.push_back(toolBar.get());
    }
  }
  std::ranges::stable_sort(toolBars, {}, &ToolBar::m_order);
  return toolBars;
}

float ToolBarManager::thickness() const { return GetFrameHeightWithSpacing() + GetStyle().WindowPadding.y * 2; }

void ToolBarManager::restoreState() {
  if (m_settingsGeneration == settingsGeneration) {
    return;
  }
  m_settingsGeneration = settingsGeneration;
  // The user's own toolbars are made again from what was saved
  const std::string prefix = m_id + "/";
  for (const auto& [name, saved] : savedToolBars) {
    if (saved.user && name.starts_with(prefix) && !toolBar(std::string_view(name).substr(prefix.size()))) {
      ToolBar& restored = addToolBarAt(saved.area, name.substr(prefix.size()), saved.title);
      restored.m_userToolBar = true;
    }
  }
  for (const auto& toolBar : m_toolBars) {
    if (const auto it = savedToolBars.find(savedName(m_id, toolBar->id())); it != savedToolBars.end()) {
      toolBar->m_area = it->second.area;
      toolBar->m_order = it->second.order;
      toolBar->m_floatingPos = it->second.floatingPos;
      toolBar->m_visible = it->second.visible;
      toolBar->m_customItems = it->second.items;
    }
  }
}

void ToolBarManager::drawTopArea() {
  restoreState();
  const ImRect work = static_cast<ImGuiViewportP*>(GetMainViewport())->GetBuildWorkRect();
  m_dropZones[areaIndex(ToolBarArea::Top)] = ImRect(work.Min, {work.Max.x, work.Min.y + thickness()});
  drawArea(ToolBarArea::Top, ImGuiDir_Up);
}

void ToolBarManager::drawSideAreas() {
  const ImRect work = static_cast<ImGuiViewportP*>(GetMainViewport())->GetBuildWorkRect();
  m_dropZones[areaIndex(ToolBarArea::Left)] = ImRect(work.Min, {work.Min.x + thickness(), work.Max.y});
  m_dropZones[areaIndex(ToolBarArea::Right)] = ImRect({work.Max.x - thickness(), work.Min.y}, work.Max);
  drawArea(ToolBarArea::Left, ImGuiDir_Left);
  drawArea(ToolBarArea::Right, ImGuiDir_Right);

  for (const auto& toolBar : m_toolBars) {
    if (toolBar->m_visible && !toolBar->isEmpty() && toolBar->m_area == ToolBarArea::Floating && m_drag.toolBar != toolBar.get()) {
      drawFloating(*toolBar);
    }
  }

  if (m_drag.toolBar) {
    // The drop zones go above everything but the toolbar that's being dragged, so it's always visible over them
    drawDropZones();
    drawFloating(*m_drag.toolBar);
    if (!IsMouseDown(ImGuiMouseButton_Left)) {
      drop();
    }
  }
  drawContextMenu();
}

void ToolBarManager::drawArea(const ToolBarArea area, const ImGuiDir dir) {
  auto toolBars = toolBarsIn(area);
  std::erase(toolBars, m_drag.toolBar);
  if (toolBars.empty()) {
    return;
  }

  const bool vertical = area != ToolBarArea::Top;
  PushStyleVar(ImGuiStyleVar_WindowPadding, {GetStyle().WindowPadding.y, GetStyle().WindowPadding.y});
  const bool open = BeginViewportSideBar(std::format("##toolbar_area_{}_{}", m_id, areaIndex(area)).c_str(), GetMainViewport(), dir, thickness(),
                                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
  PopStyleVar();
  if (open) {
    for (ToolBar* toolBar : toolBars) {
      if (!vertical && toolBar != toolBars.front()) {
        SameLine(0.f, GetStyle().ItemSpacing.x * 2);
      }
      drawToolBar(*toolBar, vertical);
    }
    if (IsWindowHovered() && !IsAnyItemHovered() && IsMouseReleased(ImGuiMouseButton_Right)) {
      OpenPopupEx(ImHashStr(("##toolbar_context_" + m_id).c_str()));
    }
  }
  End();
}

void ToolBarManager::drawFloating(ToolBar& toolBar) {
  const bool dragging = m_drag.toolBar == &toolBar;
  ImVec2 pos = dragging ? GetMousePos() - m_drag.grabOffset : toolBar.m_floatingPos;
  // Keep at least the handle on screen
  const ImGuiViewport* viewport = GetMainViewport();
  pos = ImClamp(pos, viewport->Pos, viewport->Pos + viewport->Size - ImVec2{thickness(), thickness()});
  SetNextWindowPos(pos, ImGuiCond_Always);
  SetNextWindowViewport(viewport->ID);
  PushStyleVar(ImGuiStyleVar_WindowPadding, {GetStyle().WindowPadding.y, GetStyle().WindowPadding.y});
  const bool open = Begin(std::format("##toolbar_{}_{}", m_id, toolBar.id()).c_str(), nullptr,
                          ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);
  PopStyleVar();
  if (open) {
    // Floating toolbars stay above the docks and other windows, like tool windows, but not above popups
    if (dragging || GImGui->OpenPopupStack.empty()) {
      BringWindowToDisplayFront(GetCurrentWindow());
    }
    drawToolBar(toolBar, false);
  }
  End();
}

void ToolBarManager::drawDropZones() {
  const ImGuiViewport* viewport = GetMainViewport();
  SetNextWindowPos(viewport->Pos);
  SetNextWindowSize(viewport->Size);
  SetNextWindowViewport(viewport->ID);
  Begin(std::format("##toolbar_drop_zones_{}", m_id).c_str(), nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoDocking);
  BringWindowToDisplayFront(GetCurrentWindow());
  ImDrawList* drawList = GetWindowDrawList();
  const ImVec2 mouse = GetMousePos();
  for (const ImRect& zone : m_dropZones) {
    const bool hovered = zone.Contains(mouse);
    // Light enough that the toolbars already in the area show through
    ImVec4 color = GetStyleColorVec4(ImGuiCol_DockingPreview);
    color.w *= hovered ? .6f : .25f;
    drawList->AddRectFilled(zone.Min, zone.Max, ColorConvertFloat4ToU32(color), GetStyle().FrameRounding);
    if (hovered) {
      drawList->AddRect(zone.Min, zone.Max, GetColorU32(ImGuiCol_NavCursor), GetStyle().FrameRounding, 0, 2.f);
    }
  }
  End();
}

void ToolBarManager::drawToolBar(ToolBar& toolBar, const bool vertical) {
  PushID(toolBar.id().c_str());
  BeginGroup();
  drawHandle(toolBar, vertical);

  const float buttonSize = GetFrameHeightWithSpacing();
  // Called once the toolbar is drawn: what it does may register or remove actions, which the loop is going through
  std::function<void()> triggered;
  for (const ToolBarAction* shown : shownActions(toolBar)) {
    if (!vertical) {
      SameLine();
    }
    if (!shown) {
      SeparatorEx(vertical ? ImGuiSeparatorFlags_Horizontal : ImGuiSeparatorFlags_Vertical);
      continue;
    }
    const ToolBarAction& action = *shown;

    PushID(action.id.c_str());
    const bool enabled = !action.enabled || action.enabled();
    const bool checked = action.checked && action.checked();
    const float width = vertical ? buttonSize : ImMax(buttonSize, CalcTextSize(action.text.c_str(), nullptr, true).x + GetStyle().FramePadding.x * 2);
    BeginDisabled(!enabled);
    if (checked) {
      PushStyleColor(ImGuiCol_Button, GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    if (Button(action.text.c_str(), {width, buttonSize}) && action.triggered) {
      triggered = action.triggered;
    }
    if (checked) {
      PopStyleColor();
    }
    EndDisabled();
    if (!action.toolTip.empty() && IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ActionTooltip(action.toolTipTitle.empty() ? action.text.c_str() : action.toolTipTitle.c_str(), "%s", action.toolTip.c_str());
    } else if (!action.toolTipTitle.empty() && IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetTooltip("%s", action.toolTipTitle.c_str());
    }
    PopID();
  }
  EndGroup();
  toolBar.m_rect = ImRect(GetItemRectMin(), GetItemRectMax());
  PopID();
  if (triggered) {
    triggered();
  }
}

void ToolBarManager::drawHandle(ToolBar& toolBar, const bool vertical) {
  const float buttonSize = GetFrameHeightWithSpacing();
  const float gripSize = GetFontSize() * .5f;
  const ImVec2 size = vertical ? ImVec2{buttonSize, gripSize} : ImVec2{gripSize, buttonSize};
  const ImVec2 toolBarPos = GetCursorScreenPos();
  InvisibleButton("##handle", size);
  const ImRect rect(GetItemRectMin(), GetItemRectMax());

  // A column or row of dots, like a QToolBar's handle
  const ImU32 color = GetColorU32(IsItemHovered() || IsItemActive() ? ImGuiCol_TextDisabled : ImGuiCol_Separator);
  const float spacing = gripSize * .5f;
  const ImVec2 center = rect.GetCenter();
  for (float offset = -buttonSize * .5f + spacing; offset <= buttonSize * .5f - spacing; offset += spacing) {
    const ImVec2 dot = vertical ? ImVec2{center.x + offset, center.y} : ImVec2{center.x, center.y + offset};
    GetWindowDrawList()->AddCircleFilled(dot, ImMax(1.f, gripSize * .12f), color);
  }

  if (IsItemHovered() || IsItemActive()) {
    SetMouseCursor(ImGuiMouseCursor_ResizeAll);
  }
  if (IsItemHovered() && !toolBar.m_title.empty() && !IsItemActive()) {
    SetItemTooltip("%s", toolBar.m_title.c_str());
  }
  if (IsItemActive() && IsMouseDragging(ImGuiMouseButton_Left) && !m_drag.toolBar) {
    // The toolbar comes out of its area as soon as it's dragged, and floats under the mouse until it's dropped
    m_drag = {.toolBar = &toolBar, .grabOffset = GetIO().MouseClickedPos[ImGuiMouseButton_Left] - toolBarPos};
  }
  if (IsItemHovered() && IsMouseReleased(ImGuiMouseButton_Right)) {
    OpenPopupEx(ImHashStr(("##toolbar_context_" + m_id).c_str()));
  }
}

void ToolBarManager::drawContextMenu() {
  if (BeginPopupEx(ImHashStr(("##toolbar_context_" + m_id).c_str()), ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings)) {
    drawToolBarsMenu();
    EndPopup();
  }
}

void ToolBarManager::drawToolBarsMenu() {
  for (const auto& toolBar : m_toolBars) {
    if (toolBar->isEmpty()) {
      continue;
    }
    if (bool visible = toolBar->m_visible; MenuItem(std::format("{}##{}", toolBar->m_title, toolBar->id()).c_str(), nullptr, &visible)) {
      toolBar->setVisible(visible);
      MarkIniSettingsDirty();
    }
  }
  if (m_customize) {
    Separator();
    if (MenuItem(m_customizeLabel.c_str())) {
      m_customize();
    }
  }
}

void ToolBarManager::drop() {
  ToolBar& dropped = *std::exchange(m_drag.toolBar, nullptr);
  const ImVec2 mouse = GetMousePos();

  ToolBarArea target = ToolBarArea::Floating;
  for (const ToolBarArea area : {ToolBarArea::Top, ToolBarArea::Left, ToolBarArea::Right}) {
    if (m_dropZones[areaIndex(area)].Contains(mouse)) {
      target = area;
      break;
    }
  }

  if (target == ToolBarArea::Floating) {
    dropped.m_area = ToolBarArea::Floating;
    dropped.m_floatingPos = mouse - m_drag.grabOffset;
  } else {
    // It goes before the first toolbar whose middle is past the mouse
    auto toolBars = toolBarsIn(target);
    std::erase(toolBars, &dropped);
    const ImGuiAxis axis = target == ToolBarArea::Top ? ImGuiAxis_X : ImGuiAxis_Y;
    const auto it = std::ranges::find_if(toolBars, [&](const ToolBar* toolBar) { return mouse[axis] < toolBar->m_rect.GetCenter()[axis]; });
    toolBars.insert(it, &dropped);
    dropped.m_area = target;
    for (size_t i = 0; i < toolBars.size(); ++i) {
      ToolBar* toolBar = toolBars[i];
      toolBar->m_order = static_cast<float>(i);
    }
  }
  MarkIniSettingsDirty();
}

} // namespace ImGui
