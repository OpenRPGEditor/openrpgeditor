#include "Editor/Database/RecordPickers.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/RecordEditor.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/Glacier.hpp"
#include <algorithm>

namespace editor {
using glacier::tr;
using glacier::trFormat;

RecordPickers::RecordPickers(DatabasePages& pages, RecordEditor& editor)
: m_pages(pages)
, m_editor(editor) {
  m_icons.setOpen(false);
  m_objects.setOpen(false);
  m_images.setOpen(false);
  m_editor.objectRequested.connect([this](std::string kind, int id) {
    openObject(kind, id);
  });

  m_objects.accepted.connect([this] {
    m_editor.setObject(m_objects.selectedId());
  });

  m_editor.imageRequested.connect([this](std::string folder, std::string name) {
    m_images.open(folder, name, [side = folder == "sv_enemies"](std::string_view key) {
      auto* resources = ResourceManager::instance();
      return side ? resources->loadSVEnemyImage(key) : resources->loadEnemyImage(key);
    });
  });

  m_images.accepted.connect([this] {
    m_editor.setImage(m_images.selectedImage());
  });

  m_editor.iconRequested.connect([this](int current) {
    openIcons(current);
  });

  m_icons.accepted.connect([this] {
    m_editor.setIcon(m_selected);
  });

  m_sheet = m_icons.emplaceChild<CheckerboardButton>();
  m_sheet->setOverlay([this](auto& renderer, glacier::Rect bounds) {
    drawIcons(renderer, bounds);
  });

  m_buttons[0] = m_icons.emplaceChild<glacier::PushButton>();
  m_buttons[1] = m_icons.emplaceChild<glacier::PushButton>();
  m_buttons[0]->clicked.connect([this] {
    m_icons.accept();
  });

  m_buttons[1]->clicked.connect([this] {
    m_icons.reject();
  });
}

bool RecordPickers::isOpen() const {
  return m_objects.isOpen() || m_images.isOpen() || m_icons.isOpen();
}

void RecordPickers::close() {
  if (m_objects.isOpen()) {
    m_objects.reject();
  }

  if (m_images.isOpen()) {
    m_images.reject();
  }

  if (m_icons.isOpen()) {
    m_icons.reject();
  }
}

void RecordPickers::openObject(const std::string& kind, int current) {
  const auto group = std::ranges::find(constants::groups, kind, &constants::Group::key);
  if (group == constants::groups.end()) {
    return;
  }

  ObjectPicker::Objects names;
  ObjectPicker::Commit commit;
  if (kind == "switches") {
    if (!m_pages.readNames(false, names)) {
      return;
    }

    commit = [this](const auto& before, const auto& after) {
      return m_pages.setNames(false, before, after);
    };
  } else {
    names = m_pages.constantNames(kind);
  }

  if (kind == "animations") {
    names[-1] = glacier::tr("Normal Attack");
    names[0] = glacier::tr("None");
  }

  m_objects.open(glacier::tr(group->title), std::move(names), current, m_grouped, std::move(commit));
}

void RecordPickers::openIcons(int current) {
  m_atlas = ResourceManager::instance()->loadSystemImage("IconSet").withFilter(glacier::render::TextureFilter::Nearest);
  m_columns = int(m_atlas.width() / 32);
  m_rows = int(m_atlas.height() / 32);
  m_first = 0;
  m_grid = {};
  m_buttons[0]->setText(glacier::tr("OK"));
  m_buttons[1]->setText(glacier::tr("Cancel"));
  m_buttons[0]->setEnabled(m_columns > 0 && m_rows > 0);
  m_icons.setOpen(true);
  m_sheet->setFocused(true);
  select(current);
}

void RecordPickers::select(int index) {
  if (!m_columns || !m_rows) {
    m_icons.setTitle(glacier::tr("IconSet unavailable"));
    return;
  }

  m_selected = glacier::util::clamp(index, 0, m_columns * m_rows - 1);
  int row = m_selected / m_columns;
  m_first = glacier::util::clamp(m_first, row - m_visible + 1, row);
  m_icons.setTitle(glacier::trFormat("Icon {}", m_selected));
}

void RecordPickers::drawIcons(glacier::render::Renderer& renderer, glacier::Rect bounds) {
  if (!m_columns || !m_rows || bounds.width <= 0 || bounds.height <= 0) {
    return;
  }

  const float cell = glacier::util::min(32.f, bounds.width / m_columns);
  m_visible = glacier::util::clamp(int(bounds.height / cell), 1, m_rows);
  m_first = glacier::util::clamp(m_first, 0, m_rows - m_visible);
  m_grid = {bounds.x + (bounds.width - cell * m_columns) / 2, bounds.y, cell * m_columns, cell * m_visible};
  renderer.drawImageRegion(m_grid, m_atlas, {0, float(m_first) / m_rows, 1, float(m_visible) / m_rows}, 1.f);
  const glacier::Rect cursor{m_grid.x + cell * (m_selected % m_columns), m_grid.y + cell * (m_selected / m_columns - m_first), cell, cell};
  renderer.drawRectBorder(cursor, glacier::Color::fromHex(0x151515), 3);
  renderer.drawRectBorder(cursor.inset(glacier::Margins::uniform(1)), glacier::Color::fromHex(0xffffff), 1);
}

bool RecordPickers::handle(const glacier::render::InputEvent& event) {
  if (m_objects.isOpen()) {
    return m_objects.handle(event);
  }

  if (m_images.isOpen()) {
    return m_images.handle(event);
  }

  if (!m_icons.isOpen()) {
    return false;
  }

  using enum glacier::render::InputEventType;
  if (m_icons.handleMove(event, m_viewport)) {
    return true;
  }

  const glacier::Vec2 p{event.x, event.y};
  glacier::FocusChain focus(m_icons);
  if (event.type == KeyEscape) {
    m_icons.reject();
  } else if (event.type == MouseWheel) {
    m_first = glacier::util::clamp(m_first - int(event.y) * 3, 0, glacier::util::max(0, m_rows - m_visible));
  } else if (event.type == MouseMove) {
    for (auto* widget : focus.tabStops()) {
      widget->setHovered(widget->geometry().contains(p));
    }
  } else if (event.type == MouseDown && event.button == 1 && m_grid.width > 0 && m_grid.contains(p)) {
    focus.handleEvent(event);
    const float cell = m_grid.width / m_columns;
    select((m_first + int((p.y - m_grid.y) / cell)) * m_columns + int((p.x - m_grid.x) / cell));
    if (event.clicks >= 2) {
      m_icons.accept();
    }
  } else if (m_sheet->isFocused() && (event.type == KeyLeft || event.type == KeyRight || event.type == KeyUp || event.type == KeyDown)) {
    select(m_selected + (event.type == KeyRight) - (event.type == KeyLeft) + m_columns * ((event.type == KeyDown) - (event.type == KeyUp)));
  } else if ((event.type == KeyEnter || event.type == KeySpace) && m_sheet->isFocused() && m_buttons[0]->isEnabled()) {
    m_icons.accept();
  } else if (!focus.handleEvent(event) && event.type == MouseDown && event.button == 1) {
    for (auto* b : m_buttons) {
      if (b && b->isEnabled() && b->geometry().contains(p)) {
        b->click();
      }
    }
  }

  return true;
}

void RecordPickers::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_objects.isOpen()) {
    return m_objects.render(renderer, theme);
  }

  if (m_images.isOpen()) {
    return m_images.render(renderer, theme);
  }

  if (!m_icons.isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  m_viewport = {0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  m_icons.layoutIn(m_viewport, {550, 500});
  auto area = m_icons.contentsRect().inset(glacier::Margins::uniform(12));
  m_sheet->setGeometry({area.x, area.y, area.width, area.height - 42});
  m_footer.layout({area.x, area.y + area.height - 32, area.width, 32}, m_buttons);
  renderer.drawRectFilled(m_viewport, glacier::Color::fromHex(0, .3f));
  m_icons.render(renderer, theme);
}
} // namespace editor
