#include "Editor/Map/RegionTools.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/RegionDefinitions.hpp"
#include "Editor/Map/RegionOverlay.hpp"
#include "Editor/Map/RegionTools.ui.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <ranges>
#include <string>

namespace editor {
RegionTools::RegionTools(RegionOverlay& overlay)
: m_overlay(overlay) {
  FormBindings form(m_form, "RegionTools");
  if (!form.load<glacier::generated::REGION_TOOLS>()) {
    return;
  }

  form.bind(m_controls, "controls");
  form.bind(m_polygon, "polygon");
  form.bind(m_isolate, "isolate");
  form.bind(m_ids, "ids");
  form.bind(m_names, "names");
  form.bind(m_edges, "edges");
  form.bind(m_selected, "selected");
  form.bind(m_define, "define");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_selected->setMaximumSize({.width = 140, .height = m_selected->maximumSize().height});
  for (auto* toggle : {m_polygon, m_isolate, m_ids, m_names, m_edges}) {
    toggle->setIndicatorScale(.75f);
  }

  m_polygon->setToolTip(glacier::tr("Click corners to draw. Drag a corner, edge or island to move it. Shift-drag to select part of an island."));
  m_isolate->setToolTip(glacier::tr("Show only the selected region"));
  m_ids->setToolTip(glacier::tr("Display region IDs"));
  m_names->setToolTip(glacier::tr("Display region names where they fit"));
  m_edges->setToolTip(glacier::tr("Outline islands and holes"));
  m_define->setToolTip(glacier::tr("Edit region names and colors or jump to a region"));

  using glacier::Key;
  m_shortcuts = {
      Shortcut{.key = Key::P, .button = m_polygon}, Shortcut{.key = Key::I, .button = m_isolate}, Shortcut{.key = Key::D, .button = m_ids},
      Shortcut{.key = Key::N, .button = m_names},   Shortcut{.key = Key::E, .button = m_edges},   Shortcut{.key = Key::R, .button = m_define},
  };
  for (const auto& [key, button] : m_shortcuts) {
    button->setToolTip(std::format("{} ({})", button->toolTip(), glacier::shortcutName(key)));
  }

  m_define->clicked.connect([this] {
    defineRequested.emit();
  });

  m_polygon->toggled.connect([this](bool active) {
    if (m_updating) {
      return;
    }

    setPolygon(active);
    polygonChanged.emit(active);
  });

  m_isolate->toggled.connect([this](bool enabled) {
    m_overlay.cancel();
    m_overlay.isolate = enabled;
  });

  m_ids->toggled.connect([this](bool enabled) {
    m_overlay.showIds = enabled;
  });

  m_names->toggled.connect([this](bool enabled) {
    m_overlay.showNames = enabled;
  });

  m_edges->toggled.connect([this](bool enabled) {
    m_overlay.showOutlines = enabled;
  });
}

float RegionTools::heightForWidth(float width) {
  if (!m_ready) {
    return 0;
  }

  const std::array<glacier::Widget*, 7> items{m_selected, m_define, m_polygon, m_isolate, m_ids, m_names, m_edges};
  std::array<glacier::Size, 7> hints{};
  std::ranges::transform(items, hints.begin(), [](const auto* item) {
    return item->sizeHint();
  });

  if (m_width == width && m_hints == hints) {
    return m_height;
  }

  // Measure the same grid we install so captions, translations and font changes all count.
  const auto populate = [&](glacier::GridLayout& grid, int columns) {
    grid.setMargins(glacier::Margins::uniform(0));
    grid.setSpacing(columns == 7 ? 6 : 4);
    if (columns == 7 || columns == 1) {
      int index = 0;
      for (auto* item : items) {
        grid.addWidget(item, index / columns, index % columns);
        ++index;
      }

      grid.setColumnStretch(0, 1);
      return;
    }

    const int buttonSpan = columns >= 3 ? 2 : 1;
    grid.addWidget(m_selected, 0, 0, 1, columns - buttonSpan);
    grid.addWidget(m_define, 0, columns - buttonSpan, 1, buttonSpan);
    int index = 0;
    for (auto* item : items | std::views::drop(2)) {
      grid.addWidget(item, 1 + (index / columns), index % columns);
      ++index;
    }

    for (int i = 0; i < columns; ++i) {
      grid.setColumnStretch(i, 1);
    }
  };

  for (const int columns : {7, 5, 3, 2, 1}) {
    glacier::GridLayout trial;
    populate(trial, columns);
    const auto size = trial.sizeHint();
    if (columns > 1 && size.width > width) {
      continue;
    }

    if (columns != m_columns) {
      populate(*m_controls->setLayout<glacier::GridLayout>(), columns);
      m_columns = columns;
    }

    m_width = width;
    m_height = size.height;
    m_hints = hints;
    break;
  }

  return m_height;
}

bool RegionTools::handleShortcut(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (!m_ready || m_overlay.active() || (event.type != KeyCharacter && event.type != KeyInput) || event.modifiers() != glacier::KeyModifier::NoModifier) {
    return false;
  }

  const auto key = event.key == glacier::Key::Unknown ? event.physicalKey : event.key;
  for (const auto& [binding, button] : m_shortcuts) {
    if (key != binding) {
      continue;
    }

    if (!button->isEnabled() || !button->isVisible()) {
      return false;
    }

    button->click();
    return true;
  }

  return false;
}

void RegionTools::reset() {
  if (!m_ready) {
    return;
  }

  setPolygon(false);
  m_isolate->setChecked(false);
  m_ids->setChecked(true);
  m_names->setChecked(true);
  m_edges->setChecked(true);
}

void RegionTools::setPolygon(bool active) {
  if (!m_ready) {
    return;
  }

  m_overlay.cancel();
  m_overlay.enabled = active;
  m_updating = true;
  m_polygon->setChecked(active);
  m_updating = false;
}

void RegionTools::setRegion(int id, const RegionDefinitions& regions) {
  if (!m_ready) {
    return;
  }

  const auto& name = regions.name(id);
  std::string label;
  if (id == 0) {
    label = glacier::tr("Erase region");
  } else if (name.empty()) {
    label = glacier::trFormat("Region {}", id);
  } else {
    label = std::format("{} · {}", id, name);
  }

  m_selected->setText(label);
  m_selected->setToolTip(label);
  m_define->setEnabled(regions.writable());
}
} // namespace editor
