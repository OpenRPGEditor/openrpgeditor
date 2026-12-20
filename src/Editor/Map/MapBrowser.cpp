#include "Editor/Map/MapBrowser.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapBrowser.ui.hpp"

#include "glacier/widgets/core/FocusChain.hpp"
#include <SDL3/SDL_stdinc.h>

namespace editor {
using namespace glacier;

MapBrowser::MapBrowser(Project& project)
: m_project(project) {
  m_form.factory().registerType<MapTree>("MapTree", "Maps", "TreeView");
  FormBindings form(m_form, "MapBrowser");
  if (!form.load<generated::MapBrowser>())
    return;
  form.bind(m_tree, "maps");
  form.bind(m_search, "searchMaps");
  form.bind(m_previous, "previousMap");
  form.bind(m_next, "nextMap");
  form.bind(m_clear, "clearSearch");
  if (!form.valid())
    return;
  m_ready = true;
  m_search->setToolTip(tr("Find a map by name or ID (Ctrl+F)"));
  m_search->textChanged.connect([this](std::string_view) {
    if (!m_updating)
      refresh();
  });
  m_clear->setToolTip(tr("Clear search (Esc)"));
  m_clear->clicked.connect([this] {
    m_search->setText({});
    find();
  });
  m_previous->setToolTip(tr("Previous match (Shift+F3)"));
  m_next->setToolTip(tr("Next match (F3)"));
  m_previous->clicked.connect([this] { moveToMatch(-1); });
  m_next->clicked.connect([this] { moveToMatch(1); });
  m_tree->expansionChanged.connect([this](int row, bool expanded) {
    const int index = m_tree->mapIndex(row);
    if (!m_updating && !filtering() && index >= 0)
      m_project.maps[index].expanded = expanded;
  });
  m_tree->selectionChanged.connect([this](int row) {
    const int index = m_tree->mapIndex(row);
    if (!m_updating && index >= 0)
      mapRequested.emit(index);
  });
  refresh();
}

bool MapBrowser::focused() const { return m_search->isFocused() || m_tree->isFocused() || m_next->isFocused() || m_previous->isFocused() || m_clear->isFocused(); }

void MapBrowser::find() {
  for (auto* control : FocusChain(m_form).controls())
    control->setFocused(control == m_search);
}

void MapBrowser::open(int index) {
  m_updating = true;
  m_search->setText({});
  m_active = index;
  refresh();
}

void MapBrowser::select(int index) {
  m_active = index;
  m_updating = true;
  m_tree->setSelectedRow(m_tree->rowForMap(index));
  m_updating = false;
}

void MapBrowser::refresh() {
  m_updating = true;
  const std::string query(m_search->text());
  m_matches.clear();
  std::vector<bool> visible(m_project.maps.size(), query.empty());
  std::vector<bool> matches(m_project.maps.size());
  if (!query.empty()) {
    for (int index = 0; index < int(m_project.maps.size()); ++index) {
      const auto& map = m_project.maps[index];
      if (!SDL_strcasestr(map.name.c_str(), query.c_str()) && !std::format("{:03}", map.id).contains(query))
        continue;
      matches[index] = true;
      // Parent rows are context, not additional search hits. Stop at a
      // previously visited path, even if the parent links contain a cycle.
      int parent = index;
      while (parent >= 0 && !visible[parent]) {
        visible[parent] = true;
        parent = m_project.indexOfMap(m_project.maps[parent].parentId);
      }
    }
  } else if (m_active >= 0) {
    m_project.revealMap(m_active);
  }
  m_tree->populate(m_project, visible, !query.empty());
  if (!query.empty()) {
    for (const int index : m_tree->orderedIndices())
      if (matches[index])
        m_matches.push_back(index);
    if (m_matches.empty())
      m_tree->roots().front().children.emplace_back(tr("No matching maps"));
  }
  m_previous->setEnabled(!m_matches.empty());
  m_next->setEnabled(!m_matches.empty());
  m_clear->setEnabled(!query.empty());
  select(m_active);
  m_tree->centerSelection();
}

void MapBrowser::moveToMatch(int direction) {
  if (m_matches.empty())
    return;
  const auto count = int(m_matches.size());
  const auto found = std::ranges::find(m_matches, m_active);
  int match = found == m_matches.end() ? (direction > 0 ? 0 : count - 1) : (int(found - m_matches.begin()) + count + direction) % count;
  const int index = m_matches[match];
  if (m_tree->rowForMap(index) < 0)
    refresh();
  m_tree->setSelectedRow(m_tree->rowForMap(index));
  m_tree->centerSelection();
}

bool MapBrowser::handle(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (event.type == KeyFind) {
    find();
    return true;
  }
  if (event.type == KeyFindNext || (m_search->isFocused() && (event.type == KeyEnter || event.type == KeyDown || event.type == KeyUp))) {
    if (!filtering())
      find();
    else
      moveToMatch(event.shift || event.type == KeyUp ? -1 : 1);
    return true;
  }
  if (focused() && event.type == KeyEscape && filtering()) {
    m_search->setText({});
    return true;
  }
  if (m_search->isFocused() && event.type == KeyDelete) {
    m_search->setText({});
    return true;
  }
  return m_form.handleEvent(event);
}
} // namespace editor
