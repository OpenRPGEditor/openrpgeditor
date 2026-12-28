#include "Editor/Map/MapBrowser.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapBrowser.ui.hpp"

#include "glacier/util/Math.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <algorithm>
#include <iterator>
#include <SDL3/SDL_stdinc.h>

namespace editor {
using glacier::tr;

namespace {
template <typename Menu>
void separateGroup(Menu& menu) {
  if constexpr (requires { menu.addSeparator(); }) {
    menu.addSeparator();
  }
}

MapTreeDocument::Drop placement(glacier::TreeView::DropPosition value) {
  using enum glacier::TreeView::DropPosition;
  if (value == Before) {
    return MapTreeDocument::Drop::Before;
  }

  if (value == After) {
    return MapTreeDocument::Drop::After;
  }

  return MapTreeDocument::Drop::Into;
}
} // namespace

MapBrowser::MapBrowser(Project& project)
: m_project(project) {
  m_form.factory().registerType<MapTree>("MapTree", "Maps", "TreeView");
  FormBindings form(m_form, "MapBrowser");
  if (!form.load<glacier::generated::MAP_BROWSER>()) {
    return;
  }

  form.bind(m_tree, "maps");
  form.bind(m_search, "searchMaps");
  form.bind(m_previous, "previousMap");
  form.bind(m_next, "nextMap");
  form.bind(m_clear, "clearSearch");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_search->setToolTip(glacier::tr("Find a map by name or ID (Ctrl+F)"));
  m_search->textChanged.connect([this](std::string_view) {
    if (!m_updating) {
      refresh();
    }
  });

  m_clear->setToolTip(glacier::tr("Clear search (Esc)"));
  m_clear->clicked.connect([this] {
    m_search->setText({});
    find();
  });

  m_previous->setToolTip(glacier::tr("Previous match (Shift+F3)"));
  m_next->setToolTip(glacier::tr("Next match (F3)"));
  m_previous->clicked.connect([this] {
    moveToMatch(-1);
  });

  m_next->clicked.connect([this] {
    moveToMatch(1);
  });

  m_tree->expansionChanged.connect([this](int row, bool expanded) {
    const int index = m_tree->mapIndex(row);
    if (!m_updating && !filtering() && index >= 0) {
      auto& map = m_project.maps[index];
      if (m_document) {
        if (!m_document->setExpanded(map.id, expanded)) {
          failed.emit(m_document->error());
        }
      } else {
        map.expanded = expanded;
      }
    }
  });

  m_tree->selectionChanged.connect([this](int row) {
    const int index = m_tree->mapIndex(row);
    if (!m_updating && index >= 0) {
      mapRequested.emit(index);
    }
  });

  m_tree->setDropValidator([this](glacier::TreeView::Drop drop) {
    return m_document && m_document->canMove(mapId(drop.source), mapId(drop.target), placement(drop.position));
  });

  m_tree->moveRequested.connect([this](glacier::TreeView::Drop drop) {
    if (!m_document) {
      return;
    }

    if (m_document->move(mapId(drop.source), mapId(drop.target), placement(drop.position))) {
      refresh();
      changed.emit();
    } else if (!m_document->error().empty()) {
      failed.emit(m_document->error());
    }
  });

  refresh();
}

bool MapBrowser::focused() const {
  return m_search->isFocused() || m_tree->isFocused() || m_next->isFocused() || m_previous->isFocused() || m_clear->isFocused();
}

void MapBrowser::find() {
  for (auto* control : glacier::FocusChain(m_form).controls()) {
    control->setFocused(control == m_search);
  }
}

void MapBrowser::setDocument(MapTreeDocument& document) {
  m_document = &document;
  refresh();
}

void MapBrowser::clearDocument() {
  m_document = nullptr;

  if (m_menu) {
    m_menu->closeMenus();
  }

  if (m_ready) {
    m_tree->setDragDropEnabled(false);
  }
}

void MapBrowser::open(int index) {
  if (m_document && index >= 0 && index < int(m_project.maps.size())) {
    m_document->setCurrent(m_project.maps[index].id);
  }

  m_updating = true;
  m_search->setText({});
  m_active = index;
  refresh();
}

void MapBrowser::select(int index) {
  if (!m_updating && m_document && index >= 0 && index < int(m_project.maps.size())) {
    m_document->setCurrent(m_project.maps[index].id);
  }

  m_active = index;
  m_updating = true;
  m_tree->setSelectedRow(m_tree->rowForMap(index));
  m_updating = false;
}

void MapBrowser::refresh() {
  if (m_menu) {
    m_menu->closeMenus();
  }

  if (m_document && m_document->info(m_project.editMapId)) {
    m_active = m_project.indexOfMap(m_project.editMapId);
  } else if (m_active >= int(m_project.maps.size())) {
    m_active = -1;
  }

  m_updating = true;
  const std::string query(m_search->text());
  m_matches.clear();
  std::vector<bool> visible(m_project.maps.size(), query.empty());
  std::vector<bool> matches(m_project.maps.size());
  if (!query.empty()) {
    for (int index = 0; index < int(m_project.maps.size()); ++index) {
      const auto& map = m_project.maps[index];
      if (!SDL_strcasestr(map.name.c_str(), query.c_str()) && !std::format("{:03}", map.id).contains(query)) {
        continue;
      }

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

  m_tree->populate(m_project, visible, !query.empty(), m_document);
  m_tree->setDragDropEnabled(m_document && !m_project.maps.empty() && m_document->info(m_project.maps.front().id));
  if (!query.empty()) {
    for (const int index : m_tree->orderedIndices()) {
      if (matches[index]) {
        m_matches.push_back(index);
      }
    }

    if (m_matches.empty()) {
      m_tree->roots().front().children.emplace_back(glacier::tr("No matching maps")).draggable = false;
    }
  }

  m_previous->setEnabled(!m_matches.empty());
  m_next->setEnabled(!m_matches.empty());
  m_clear->setEnabled(!query.empty());
  select(m_active);
  m_tree->centerSelection();
}

void MapBrowser::moveToMatch(int direction) {
  if (m_matches.empty()) {
    return;
  }

  const auto count = int(m_matches.size());
  const auto found = std::ranges::find(m_matches, m_active);
  int match = found == m_matches.end() ? (direction > 0 ? 0 : count - 1) : (int(found - m_matches.begin()) + count + direction) % count;
  const int index = m_matches[match];
  if (m_tree->rowForMap(index) < 0) {
    refresh();
  }

  m_tree->setSelectedRow(m_tree->rowForMap(index));
  m_tree->centerSelection();
}

int MapBrowser::mapId(int row) const {
  if (row == 0) {
    return 0;
  }

  int index = m_tree->mapIndex(row);
  return index >= 0 && index < int(m_project.maps.size()) ? m_project.maps[index].id : -1;
}

bool MapBrowser::enabled(Action action, int id) const {
  if (!m_document || id < 0 || (id && !m_document->info(id))) {
    return false;
  }

  switch (action) {
  case Action::New:
  case Action::Sample:
    return true;
  case Action::Merge:
  case Action::Delete:
    return id && m_project.maps.size() > 1;
  case Action::Paste:
    return canPaste && canPaste();
  case Action::Dungeon:
    return id && canGenerateDungeon && canGenerateDungeon();
  default:
    return id != 0;
  }
}

void MapBrowser::request(Action action, int id) {
  if (enabled(action, id)) {
    actionRequested.emit(action, id);
  }
}

void MapBrowser::toggleState(int id, MapStateType state) {
  if (!m_project.extensionsEnabled || !m_document) {
    return;
  }

  if (!m_document->setState(id, m_document->state(id) == state ? MapStateType::None : state)) {
    failed.emit(m_document->error());
    return;
  }

  refresh();
  changed.emit();
}

void MapBrowser::showMenu(int row, glacier::Vec2 point) {
  int id = mapId(row);
  if (id < 0 || m_project.maps.empty() || !m_document->info(m_project.maps.front().id)) {
    return;
  }

  m_tree->cancelDrag();
  for (auto* widget : glacier::FocusChain(m_form).controls()) {
    widget->setFocused(widget == m_tree);
  }

  m_tree->setSelectedRow(row);
  // A failed map switch restores the active row synchronously.
  if (m_tree->selectedRow() != row) {
    return;
  }

  m_menu.reset();
  m_commands.clear();
  m_groups.clear();
  const auto startGroup = [&] {
    m_groups.push_back(static_cast<int>(m_commands.size()));
  };

  auto add = [&](std::string title, std::string shortcut, auto invoke) {
    auto* item = m_commands.emplace_back(std::make_unique<glacier::Action>(std::move(title))).get();
    item->setShortcut(std::move(shortcut));
    item->triggered.connect([invoke](bool) {
      invoke();
    });

    return item;
  };

  auto command = [&](Action action, std::string title, std::string shortcut = {}) {
    auto* item = add(std::move(title), std::move(shortcut), [this, id, action] {
      request(action, id);
    });

    item->setEnabled(enabled(action, id));
  };

  if (id) {
    command(Action::Properties, glacier::tr("Edit…"), "Enter");
  }

  command(Action::New, glacier::tr("New…"), "Ctrl+N");
  command(Action::Sample, glacier::tr("Load Preset…"));
  if (id) {
    command(Action::SavePreset, glacier::tr("Save Preset…"));
  }

  startGroup();

  if (id != 0) {
    command(Action::Cut, tr("Cut"), "Ctrl+X");
    command(Action::Copy, glacier::tr("Copy"), "Ctrl+C");
  }

  command(Action::Paste, glacier::tr("Paste"), "Ctrl+V");
  if (id) {
    command(Action::Delete, glacier::tr("Delete"), "Del");
  }

  startGroup();
  add(glacier::tr("Find…"), "Ctrl+F", [this] {
    find();
  });

  add(glacier::tr("Find Next"), "F3", [this] {
    moveToMatch(1);
  })->setEnabled(!m_matches.empty());
  add(glacier::tr("Find Previous"), "Shift+F3", [this] {
    moveToMatch(-1);
  })->setEnabled(!m_matches.empty());
  if (id) {
    startGroup();
    command(Action::Merge, tr("Merge Maps…"));
    command(Action::Split, tr("Split Map…"));
    command(Action::Shift, glacier::tr("Shift…"));
    if (enabled(Action::Dungeon, id)) {
      command(Action::Dungeon, glacier::tr("Generate Dungeon…"));
    }

    if (m_project.extensionsEnabled) {
      auto status = [&](MapStateType state, std::string label) {
        auto* item = add(std::move(label), {}, [this, id, state] {
          toggleState(id, state);
        });

        item->setCheckable(true);
        item->setChecked(m_document->state(id) == state);
      };

      startGroup();
      status(MapStateType::WorkInProgress, glacier::tr("Work in Progress"));
      status(MapStateType::LowPriority, glacier::tr("Low Priority"));
    }
  }

  m_anchor = point;
  m_pages = {0};
  m_page = 0;
  m_viewportHeight = -1;
  buildMenuPage();
}

void MapBrowser::fitMenu(float height) {
  if (height == m_viewportHeight) {
    return;
  }

  m_viewportHeight = height;
  const int first = m_pages.at(m_page);

  if (m_pages.size() > 1) {
    m_pages = {0};
    m_page = 0;
    buildMenuPage();
  }

  const auto bounds = m_menu->dropdownRect(0);
  if (bounds.height <= height) {
    return;
  }

  // Measure the full menu before splitting it. A separator consumes height
  // only between commands on the same page and never takes a command slot.
  const auto row = m_menu->actionRect(0, 0);
  const bool hasSeparators = m_menu->menus().front()->actions().size() > m_commands.size();
  const auto gap = hasSeparators ? m_menu->actionRect(0, m_groups.front()).height : 0.F;
  const auto available = height - (2 * (row.y - bounds.y));
  m_singleLink = available < 3 * row.height;
  const float space = available - ((m_singleLink ? 1.F : 2.F) * row.height);
  float used = 0;

  for (int index = 0; index < std::ssize(m_commands); ++index) {
    const float line = std::ranges::contains(m_groups, index) ? gap : 0.F;

    if (index > m_pages.back() && used + line + row.height > space) {
      m_pages.push_back(index);
      used = 0;
    }

    used += row.height + (index == m_pages.back() ? 0.F : line);
  }

  // Keep the previous leading command visible as the user resizes the dock.
  m_page = static_cast<int>(std::ranges::upper_bound(m_pages, first) - m_pages.begin()) - 1;
  buildMenuPage();
}

void MapBrowser::buildMenuPage() {
  m_pageChanged = false;
  m_menu = std::make_unique<glacier::MenuBar>();
  auto* menu = m_menu->addMenu({});
  const int first = m_pages.at(m_page);
  const bool hasNext = m_page + 1 < std::ssize(m_pages);
  const int last = hasNext ? m_pages.at(m_page + 1) : static_cast<int>(m_commands.size());
  const auto page = [&](std::string label, int target) {
    auto* item = menu->emplaceChild<glacier::Action>(std::move(label), menu);
    item->triggered.connect([this, target](bool) {
      m_page = target;
      m_pageChanged = true;
    });

    menu->addAction(item);
  };

  if (m_page != 0 && !m_singleLink) {
    page(tr("↑ Previous actions"), m_page - 1);
  }

  for (int index = first; index < last; ++index) {
    if (index != first && std::ranges::contains(m_groups, index)) {
      separateGroup(*menu);
    }

    menu->addAction(m_commands.at(index).get());
  }

  if (hasNext) {
    page(tr("↓ More actions"), m_page + 1);
  } else if (m_page != 0 && m_singleLink) {
    page(tr("↑ First actions"), 0);
  }

  const auto point = m_anchor;
  m_menu->setOpenMenuIndex(0);
  m_menu->setGeometry({point.x - m_menu->menuHeaderRect(0).x, point.y, 0, 0});
}

void MapBrowser::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme, glacier::Rect viewport) {
  if (!menuOpen()) {
    return;
  }

  fitMenu(viewport.height);
  auto rect = m_menu->dropdownRect(0);
  const float left = glacier::util::clamp(m_anchor.x, viewport.x, glacier::util::max(viewport.x, viewport.right() - rect.width));
  const float top = glacier::util::clamp(m_anchor.y, viewport.y, glacier::util::max(viewport.y, viewport.bottom() - rect.height));
  m_menu->setGeometry({.x = left + m_menu->geometry().x - rect.x, .y = top, .width = 0, .height = 0});
  m_menu->renderOpenPopup(renderer, theme);
}

bool MapBrowser::handle(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (menuOpen()) {
    if (event.type == MouseDown && event.button == 3) {
      m_menu->closeMenus();
    } else {
      if (event.type == MouseWheel && m_pages.size() > 1) {
        const int target = m_page + (event.y < 0 ? 1 : -1);
        if (event.y != 0 && target >= 0 && target < std::ssize(m_pages)) {
          m_page = target;
          buildMenuPage();
        }

        return true;
      }

      if (m_menu->handleEvent(event)) {
        // Replace the active menu only after the triggering action returned.
        if (m_pageChanged) {
          buildMenuPage();
        }

        return true;
      }

      return event.type != FocusLost && event.type != Quit && event.type != WindowMoved && event.type != Resize && event.type != DpiChanged;
    }
  }

  if (m_document && event.type == MouseDown && event.button == 3 && m_tree->geometry().contains({event.x, event.y})) {
    const int row = m_tree->rowAt({event.x, event.y});
    if (row >= 0) {
      showMenu(row, {event.x, event.y});
    }

    return true;
  }

  if (m_document && m_tree->isFocused() && !m_tree->isDragging()) {
    const auto row = m_tree->selectedRow();
    const int id = mapId(row);
    if (id >= 0) {
      switch (event.type) {
      case KeyEnter:
        if (!id) {
          break;
        }

        request(Action::Properties, id);
        return true;
      case KeyCut:
        request(Action::Cut, id);
        return true;
      case KeyCopy:
        request(Action::Copy, id);
        return true;
      case KeyPaste:
        request(Action::Paste, id);
        return true;
      case KeyDelete:
        request(Action::Delete, id);
        return true;
      case KeyNew:
        request(Action::New, id);
        return true;
      case KeyMenu: {
        const auto bounds = m_tree->rowRect(row);
        showMenu(row, {bounds.x + 18, bounds.bottom()});
        return true;
      }
      default:
        break;
      }
    }
  }

  if (event.type == KeyFind) {
    find();
    return true;
  }

  if (event.type == KeyFindNext || (m_search->isFocused() && (event.type == KeyEnter || event.type == KeyDown || event.type == KeyUp))) {
    if (!filtering()) {
      find();
    } else {
      moveToMatch(event.shift || event.type == KeyUp ? -1 : 1);
    }

    return true;
  }

  if (event.type == KeyEscape && m_tree->isDragging()) {
    m_tree->cancelDrag();
    return true;
  }

  if (focused() && event.type == KeyEscape && filtering()) {
    m_search->setText({});
    return true;
  }

  if ((event.type == KeyUndo || event.type == KeyRedo) && m_search->isFocused()) {
    return m_search->handleEvent(event);
  }

  return m_form.handleEvent(event);
}
} // namespace editor
