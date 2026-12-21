#include "Editor/Map/RegionTools.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/RegionTools.ui.hpp"

namespace editor {
RegionTools::RegionTools(RegionOverlay& overlay)
: m_overlay(overlay) {
  FormBindings form(m_form, "RegionTools");
  if (!form.load<glacier::generated::RegionTools>()) {
    return;
  }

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
  m_polygon->setToolTip(glacier::tr("Click corners to draw. Drag a corner, edge or island to move it. Shift-drag to select part of an island."));
  m_isolate->setToolTip(glacier::tr("Show only the selected region"));
  m_ids->setToolTip(glacier::tr("Display region IDs"));
  m_names->setToolTip(glacier::tr("Display region names where they fit"));
  m_edges->setToolTip(glacier::tr("Outline islands and holes"));
  m_define->setToolTip(glacier::tr("Edit region names and colors or jump to a region"));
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
  const auto label = !id ? glacier::tr("Erase region") : name.empty() ? glacier::trFormat("Region {}", id) : std::format("{} · {}", id, name);
  m_selected->setText(label);
  m_selected->setToolTip(label);
  m_define->setEnabled(regions.writable());
}
} // namespace editor
