#include "Editor/Widgets/ImGuiExt/DockLayout.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cstdio>
#include <map>

namespace ImGui {
namespace {
// Saved layout versions by layout ID, kept for layouts that don't exist yet so they're written back out unchanged
std::map<std::string, int> savedVersions;
int settingsGeneration = 0;

void* settingsReadOpen(ImGuiContext*, ImGuiSettingsHandler*, const char* name) { return &savedVersions[name]; }

void settingsReadLine(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
  if (int version; sscanf(line, "Version=%d", &version) == 1) {
    *static_cast<int*>(entry) = version;
  }
}

void settingsClearAll(ImGuiContext*, ImGuiSettingsHandler*) {
  savedVersions.clear();
  ++settingsGeneration;
}

void settingsApplyAll(ImGuiContext*, ImGuiSettingsHandler*) { ++settingsGeneration; }

void settingsWriteAll(ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buf) {
  for (const auto& [id, version] : savedVersions) {
    buf->appendf("[%s][%s]\nVersion=%d\n\n", handler->TypeName, id.c_str(), version);
  }
}

ImGuiID dockedNode(const ImGuiID windowId) {
  ImGuiID dockId = 0;
  if (const ImGuiWindow* window = FindWindowByID(windowId)) {
    dockId = window->DockId;
  } else if (const ImGuiWindowSettings* settings = FindWindowSettingsByID(windowId)) {
    dockId = settings->DockId;
  }
  return dockId != 0 && DockBuilderGetNode(dockId) ? dockId : 0;
}

// Whether the window already has a place of its own, either docked in a node that still exists or floating
bool hasPlace(const ImGuiID windowId) {
  if (FindWindowByID(windowId)) {
    return true;
  }
  const ImGuiWindowSettings* settings = FindWindowSettingsByID(windowId);
  return settings && (settings->DockId == 0 || DockBuilderGetNode(settings->DockId));
}

ImGuiDockNode* findCentralNode(ImGuiDockNode* node) {
  if (!node || node->IsCentralNode()) {
    return node;
  }
  if (ImGuiDockNode* central = findCentralNode(node->ChildNodes[0])) {
    return central;
  }
  return findCentralNode(node->ChildNodes[1]);
}

ImGuiDir areaDirection(const DockArea area) {
  switch (area) {
  case DockArea::Left:
    return ImGuiDir_Left;
  case DockArea::Right:
    return ImGuiDir_Right;
  case DockArea::Top:
    return ImGuiDir_Up;
  case DockArea::Bottom:
    return ImGuiDir_Down;
  case DockArea::Center:
    break;
  }
  return ImGuiDir_None;
}
} // namespace

DockLayout::DockLayout(const char* id, const int version)
: m_id(id)
, m_version(version) {
  m_centralClass.ClassId = ImHashStr((m_id + "##central").c_str());
  m_centralClass.DockingAllowUnclassed = false;
  // The other central docks can only be tabs of the central area, they can't split it or anything next to it
  m_centralClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoDockingSplit | ImGuiDockNodeFlags_NoDockingSplitOther;
}

void DockLayout::registerSettingsHandler() {
  ImGuiSettingsHandler handler;
  handler.TypeName = "DockLayout";
  handler.TypeHash = ImHashStr(handler.TypeName);
  handler.ClearAllFn = settingsClearAll;
  handler.ReadOpenFn = settingsReadOpen;
  handler.ReadLineFn = settingsReadLine;
  handler.ApplyAllFn = settingsApplyAll;
  handler.WriteAllFn = settingsWriteAll;
  AddSettingsHandler(&handler);
}

void DockLayout::addDockWidget(const DockArea area, const char* name, const float size) { m_docks.push_back({.name = name, .windowId = ImHashStr(name), .area = area, .size = size}); }

void DockLayout::setCentralWidget(const char* name) {
  const ImGuiID id = ImHashStr(name);
  IM_ASSERT(std::ranges::any_of(m_docks, [id](const Dock& dock) { return dock.windowId == id && dock.area == DockArea::Center; }) && "The central widget has to be added to the central area");
  m_centralWidget = id;
}

void DockLayout::splitDockWidget(const char* first, const char* second, const ImGuiDir direction, const float size) {
  const ImGuiID firstId = ImHashStr(first);
  const auto it = std::ranges::find(m_docks, firstId, &Dock::windowId);
  IM_ASSERT(it != m_docks.end() && "The first dock has to be added before docks are placed relative to it");
  m_docks.push_back({.name = second, .windowId = ImHashStr(second), .area = it->area, .relativeTo = firstId, .direction = direction, .size = size});
}

void DockLayout::tabifyDockWidget(const char* first, const char* second) { splitDockWidget(first, second, ImGuiDir_None, 0.f); }

void DockLayout::dockSpace(const ImVec2& size, const ImGuiDockNodeFlags flags, const ImGuiWindowClass* windowClass) {
  const ImGuiID root = GetID(m_id.c_str());
  if (m_settingsGeneration != settingsGeneration) {
    m_settingsGeneration = settingsGeneration;
    restoreState(root);
  }

  bool placeAll = false;
  if (!DockBuilderGetNode(root)) {
    DockBuilderAddNode(root, flags | ImGuiDockNodeFlags_DockSpace);
    DockBuilderSetNodePos(root, GetCursorScreenPos());
    DockBuilderSetNodeSize(root, CalcItemSize(size, GetContentRegionAvail().x, GetContentRegionAvail().y));
    placeAll = true;
  }

  bool placed = false;
  for (const Dock& dock : m_docks) {
    if (placeAll || !hasPlace(dock.windowId)) {
      place(dock, root);
      placed = true;
    }
  }
  if (placed) {
    DockBuilderFinish(root);
  }
  updateCentralArea(root);

  DockSpace(root, size, flags, windowClass);
}

void DockLayout::restoreState(const ImGuiID root) {
  const auto it = savedVersions.find(m_id);
  if ((it == savedVersions.end() || it->second != m_version) && DockBuilderGetNode(root)) {
    // The saved layout is from another version, or from before layouts were versioned. Throwing the dock space away
    // undocks everything that was in it so all the docks go back to their default places.
    DockBuilderRemoveNode(root);
  }
  savedVersions[m_id] = m_version;
}

void DockLayout::updateCentralArea(const ImGuiID root) const {
  if (!m_centralWidget) {
    return;
  }
  for (const Dock& dock : m_docks) {
    if (dock.area != DockArea::Center) {
      continue;
    }
    // A window keeps its class from the last time it was set, so it's enough to set it on windows that exist. A window
    // that doesn't exist yet gets it before it can be dragged anywhere.
    if (ImGuiWindow* window = FindWindowByID(dock.windowId)) {
      window->WindowClass = m_centralClass;
    }
  }

  const ImGuiDockNode* central = findCentralNode(DockBuilderGetNode(root));
  if (central && dockedNode(m_centralWidget) != central->ID) {
    const auto it = std::ranges::find(m_docks, m_centralWidget, &Dock::windowId);
    DockBuilderDockWindow(it->name.c_str(), central->ID);
  }
}

void DockLayout::place(const Dock& dock, const ImGuiID root) const {
  if (const ImGuiID node = dock.relativeTo ? dockedNode(dock.relativeTo) : 0) {
    if (dock.direction == ImGuiDir_None) {
      DockBuilderDockWindow(dock.name.c_str(), node);
    } else {
      DockBuilderDockWindow(dock.name.c_str(), DockBuilderSplitNode(node, dock.direction, dock.size, nullptr, nullptr));
    }
    return;
  }

  // Either the dock goes straight into its area or the dock it's relative to isn't docked anywhere, in which case it
  // falls back to the area that dock was added to
  ImGuiDockNode* central = findCentralNode(DockBuilderGetNode(root));
  if (!central) {
    return;
  }
  if (dock.area == DockArea::Center) {
    DockBuilderDockWindow(dock.name.c_str(), central->ID);
    return;
  }

  // Stack the dock with the ones already in its area
  for (const Dock& other : m_docks) {
    if (&other == &dock || other.relativeTo != 0 || other.area != dock.area) {
      continue;
    }
    if (const ImGuiID node = dockedNode(other.windowId)) {
      const ImGuiDir direction = dock.area == DockArea::Left || dock.area == DockArea::Right ? ImGuiDir_Down : ImGuiDir_Right;
      DockBuilderDockWindow(dock.name.c_str(), DockBuilderSplitNode(node, direction, .5f, nullptr, nullptr));
      return;
    }
  }

  DockBuilderDockWindow(dock.name.c_str(), DockBuilderSplitNode(central->ID, areaDirection(dock.area), dock.size, nullptr, nullptr));
}

} // namespace ImGui
