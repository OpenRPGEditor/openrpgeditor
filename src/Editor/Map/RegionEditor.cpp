#include "Editor/Map/RegionEditor.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/Map/MapDocument.hpp"
#include "Editor/Map/RegionEditor.ui.hpp"
#include "Editor/Map/RegionTile.hpp"
#include "Editor/Project/Project.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <string>

namespace editor {
namespace {
bool matches(std::string_view value, std::string_view query) {
  return query.empty() || std::ranges::search(value, query, [](unsigned char a, unsigned char b) {
                            return std::tolower(a) == std::tolower(b);
                          }).begin() != value.end();
}

glacier::Image swatch(glacier::Color color) {
  const auto bytes = color.toABGR32();
  std::array<uint8_t, 16 * 16 * 4> pixels;
  for (size_t i = 0; i < pixels.size(); ++i) {
    pixels[i] = static_cast<uint8_t>(bytes >> (8 * (i % 4)));
  }

  return glacier::Image::fromRGBA8(16, 16, pixels);
}
} // namespace

RegionEditor::RegionEditor()
: glacier::Dialog(glacier::tr("Regions")) {
  setOpen(false);
  m_ready = setup();
  if (!m_ready) {
    return;
  }

  m_footer[0]->clicked.connect([this] {
    commit(false);
  });

  m_footer[1]->clicked.connect([this] {
    reject();
  });

  m_jump->clicked.connect([this] {
    commit(true);
  });

  m_filter->textChanged.connect([this](auto) {
    if (!m_loading) {
      filter();
    }
  });

  m_clear->clicked.connect([this] {
    m_filter->setText("");
  });

  m_used->toggled.connect([this](bool) {
    if (!m_loading) {
      filter();
    }
  });

  m_table->rowSelected.connect([this](int row) {
    if (!m_loading) {
      select(row);
    }
  });

  m_name->textChanged.connect([this](std::string_view name) {
    if (m_loading || !m_selected) {
      return;
    }

    if (m_draft.setName(m_selected, std::string(name))) {
      m_table->setCellText(m_table->selectedRow(), 1, std::string(name));
    }
  });

  m_reset->clicked.connect([this] {
    m_custom->setChecked(false);
  });

  m_custom->toggled.connect([this](bool) {
    updateColor();
  });

  for (auto* channel : m_rgb) {
    channel->setRange(0, 255);
    channel->valueChanged.connect([this](int) {
      updateColor();
    });
  }

  m_table->setColumnsResizable(true);
  m_translation = glacier::translations().changed.connectScoped([this] {
    refresh();
  });
}

bool RegionEditor::setup() {
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*m_form, "RegionEditor");
  if (!form.load<glacier::generated::REGION_EDITOR>()) {
    return false;
  }

  form.bind(m_table, "regions");
  form.bind(m_filter, "filter");
  form.bind(m_name, "name");
  form.bind(m_used, "used");
  form.bind(m_custom, "custom");
  form.bind(m_count, "count");
  form.bind(m_status, "status");
  form.bind(m_sample, "sample");
  form.bind(m_clear, "clear");
  form.bind(m_reset, "reset");
  form.bind(m_jump, "jump");
  form.bind(m_rgb[0], "red");
  form.bind(m_rgb[1], "green");
  form.bind(m_rgb[2], "blue");
  form.bind(m_footer[0], "ok");
  form.bind(m_footer[1], "cancel");
  return form.valid();
}

bool RegionEditor::open(MapState& map, int selectedRegion) {
  if (!m_ready || !map.regions.writable() || !projectExtensionsEnabled(map.path.parent_path().parent_path())) {
    return false;
  }

  m_map = &map;
  m_path = map.path;
  m_draft = map.regions;
  m_selected = selectedRegion > 0 && selectedRegion <= 255 ? selectedRegion : 1;
  m_icons = {};
  m_revision = 0;
  m_usage = {};
  m_ids.clear();

  m_loading = true;
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_filter->setText({});
  m_filter->clearHistory();
  m_name->clearHistory();
  m_used->setChecked(false);
  m_status->setText({});

  refreshUsage();
  setOpen(true);
  refresh();
  m_loading = false;
  filter();
  return true;
}

void RegionEditor::refresh() {
  setTitle(glacier::tr("Regions"));
  m_table->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Tiles")});
  m_table->setColumnWidth(0, 78);
  m_table->setColumnWidth(2, 80);
  m_table->setColumnAlignment(2, glacier::Alignment::Trailing);
  if (isOpen() && !m_loading) {
    select(m_table->selectedRow());
  }
}

glacier::Color RegionEditor::color(int id) const {
  auto base = regionColor(id);
  if (const auto overrideColor = m_draft.color(id)) {
    return glacier::Color::fromHex(*overrideColor, base.a);
  }

  return base;
}

void RegionEditor::refreshUsage() {
  if (m_map == nullptr || m_revision == m_map->document.revision() || m_map->path != m_path) {
    return;
  }

  const auto& document = m_map->document;
  m_revision = document.revision();
  std::array<Usage, 256> next{};
  const auto& cells = document.cells();
  for (std::size_t index = 0; index < cells.size(); ++index) {
    const auto id = cells.at(index);
    if (id == 0 || id >= next.size()) {
      continue;
    }

    auto& usage = next.at(id);
    if (usage.count++ == 0) {
      usage.first = static_cast<int>(index);
    }
  }

  const auto used = [](const Usage& entry) {
    return entry.count != 0;
  };

  if (m_used->isChecked() && !std::ranges::equal(m_usage, next, std::ranges::equal_to{}, used, used)) {
    m_usage = next;
    // An erased region must not redirect a pending jump to a different row.
    filter(false);
    return;
  }

  for (std::size_t row = 0; row < m_ids.size(); ++row) {
    const int id = m_ids.at(row);
    if (next.at(id).count != m_usage.at(id).count) {
      m_table->setCellText(static_cast<int>(row), 2, std::to_string(next.at(id).count));
    }
  }

  m_usage = next;
  updateCount();
}

void RegionEditor::updateCount() {
  const auto count = m_usage.at(m_selected).count;
  if (m_selected != 0) {
    m_count->setText(glacier::trFormat("Tiles in use: {}", count));
  } else {
    m_count->setText(m_ids.empty() ? glacier::tr("No matching regions") : glacier::tr("Select a region"));
  }

  m_jump->setEnabled(count > 0);
}

void RegionEditor::filter(bool selectFirst) {
  m_loading = true;
  m_table->clearRows();
  m_ids.clear();
  int selected = -1;
  for (int id = 1; id <= 255; ++id) {
    if (m_used->isChecked() && !m_usage[id].count) {
      continue;
    }

    auto number = std::to_string(id);
    const auto& name = m_draft.name(id);
    if (!matches(number, m_filter->text()) && !matches(name, m_filter->text())) {
      continue;
    }

    const auto row = m_table->rowCount();
    if (id == m_selected) {
      selected = row;
    }

    m_ids.push_back(id);
    m_table->addRow({number, name, std::to_string(m_usage[id].count)});
    if (m_icons[id].isNull()) {
      m_icons[id] = swatch(color(id));
    }

    m_table->setCellIcon(row, 0, m_icons[id]);
  }

  m_clear->setEnabled(!m_filter->text().empty());
  if (selectFirst && selected < 0 && !m_ids.empty()) {
    selected = 0;
  }

  m_table->setSelectedRow(selected);
  m_loading = false;
  select(selected);
}

void RegionEditor::select(int row) {
  m_loading = true;
  m_preview.reset();
  const int region = row >= 0 && row < std::ssize(m_ids) ? m_ids.at(row) : 0;
  if (region != m_selected) {
    // Different regions can share a name, so setText may leave the old undo history intact.
    m_name->clearHistory();
    m_selected = region;
  }

  m_name->setEnabled(m_selected != 0);
  m_name->setText(m_draft.name(m_selected));
  updateCount();
  m_custom->setEnabled(m_selected != 0);
  const bool custom = m_draft.color(m_selected).has_value();
  m_custom->setChecked(custom);
  m_reset->setEnabled(custom);
  const auto bytes = color(m_selected).toABGR32();
  for (size_t i = 0; i < m_rgb.size(); ++i) {
    m_rgb[i]->setValue((bytes >> (8 * i)) & 255);
    m_rgb[i]->setEnabled(custom);
  }

  m_footer[0]->setEnabled(m_selected != 0);
  m_loading = false;
}

std::optional<std::uint32_t> RegionEditor::inputColor() const {
  if (m_selected == 0 || !m_custom->isChecked()) {
    return std::nullopt;
  }

  constexpr unsigned bitsPerChannel = 8;
  std::uint32_t rgb{};
  for (const auto* channel : m_rgb) {
    rgb = (rgb << bitsPerChannel) | static_cast<std::uint32_t>(channel->previewValue());
  }

  return rgb;
}

void RegionEditor::updateColor() {
  if (m_loading || !m_selected) {
    return;
  }

  if (m_draft.setColor(m_selected, inputColor())) {
    m_icons[m_selected] = swatch(color(m_selected));
    m_table->setCellIcon(m_table->selectedRow(), 0, m_icons[m_selected]);
    select(m_table->selectedRow());
  }
}

void RegionEditor::commit(bool jump) {
  refreshUsage();
  if (!m_selected || !m_map) {
    return;
  }

  const auto first = m_usage[m_selected].first;
  const auto width = m_map->document.width;
  if (jump && (first < 0 || width <= 0)) {
    return;
  }

  if (m_map->path != m_path || !projectExtensionsEnabled(m_path.parent_path().parent_path()) || !m_map->regions.writable() || (m_draft.isModified() && !m_map->regions.apply(m_draft))) {
    m_status->setText(glacier::tr("The map or its regions changed. Close and reopen Regions."));
    return;
  }

  accept();
  if (jump) {
    jumpRequested.emit(first % width, first / width);
  }
}

void RegionEditor::layout(glacier::Rect area) {
  if (!isOpen() || !m_ready) {
    return;
  }

  refreshUsage();
  layoutIn(area, {696, 506});
  const auto bounds = geometry();
  m_form->setGeometry(bounds);
  m_box.layout({bounds.x + 12, bounds.bottom() - 45, bounds.width - 24, 40}, m_footer);

  // Keep uncommitted digits out of the region history and the cached list icons.
  std::optional<glacier::Color> preview;
  if (const auto rgb = inputColor(); rgb && rgb != m_draft.color(m_selected)) {
    preview = glacier::Color::fromHex(*rgb, regionColor(m_selected).a);
  }

  if (preview != m_preview) {
    m_preview = preview;
    const auto icon = preview ? swatch(*preview) : m_icons.at(m_selected);
    m_table->setCellIcon(m_table->selectedRow(), 0, icon);
  }

  setModifiedTitle(*this, m_draft.isModified() || preview.has_value());
}

void RegionEditor::handle(glacier::render::Renderer&, const glacier::render::InputEvent& event, glacier::Rect area) {
  if (!isOpen() || !m_ready || handleMove(event, area)) {
    return;
  }

  using enum glacier::render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (event.type == MouseMove) {
    m_pointer = {event.x, event.y};
    m_table->handleMouseMove(m_pointer);
  }

  if (event.type == MouseWheel && m_table->geometry().contains(m_pointer)) {
    m_table->handleWheel(event.y, m_pointer);
    return;
  }

  if (m_table->handleScrollBarEvent(event)) {
    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseDown && event.button == 1 && m_table->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
    m_table->handleClick(point, event.clicks);
    return;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter) {
    commit(false);
  }
}

void RegionEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen() || !m_ready) {
    return;
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
  if (!m_selected) {
    return;
  }

  const auto bounds = m_sample->geometry();
  renderer.drawRectFilled(bounds, m_preview.value_or(color(m_selected)), theme.metrics.cornerRadius);
  const auto label = std::format("{}", m_selected);
  renderer.drawText(glacier::util::centerTextInRect(bounds, renderer.measureText(label), 0, 0), label, theme.palette.textPrimary);
}
} // namespace editor
