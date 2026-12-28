#include "Editor/Map/MergeMapsDialog.hpp"
#include "Database/MapData.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/MergeEventSlots.hpp"
#include "Editor/Map/MergeMapsDialog.ui.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/Project.hpp"

#include "Editor/Map/MapMergeBounds.hpp"
#include "Editor/Map/MapPlacement.hpp"
#include "Editor/Map/MergeTilePreview.hpp"
#include "glacier/core/Cursor.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <string>
#include <vector>
#if __has_include("glacier/core/LayoutDirection.hpp")
#include "glacier/core/LayoutDirection.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>

namespace editor {
namespace generated = glacier::generated;
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Color;
using glacier::Cursor;
using glacier::Dialog;
using glacier::DialogCode;
using glacier::FocusChain;
using glacier::JsonLayout;
using glacier::Margins;
using glacier::Rect;
using glacier::SizePolicy;
using glacier::Theme;
using glacier::tr;
using glacier::trFormat;
using glacier::Vec2;

namespace {
constexpr float ZOOM_FACTOR = 1.5F;
constexpr float MAX_TILE_SIZE = 24.F;
constexpr float MIN_HIT_SIZE = 18.F;
constexpr float MIN_GRID_WIDTH = 10.F;
constexpr auto ACCEPT = std::to_underlying(glacier::DialogRole::Accept);
constexpr auto REJECT = std::to_underlying(glacier::DialogRole::Reject);
} // namespace

MergeMapsDialog::MergeMapsDialog()
: Dialog(tr("Merge Maps"))
, m_form(emplaceChild<JsonLayout>()) {
  setOpen(false);
  FormBindings bindings(*m_form, "MergeMapsDialog");

  if (!bindings.load<generated::MERGE_MAPS_DIALOG>()) {
    return;
  }

  bindings.bind(m_name, "name");
  bindings.bind(m_dimensions, "dimensions");
  bindings.bind(m_list, "maps");
  bindings.bind(m_add, "add");
  bindings.bind(m_remove, "remove");
  bindings.bind(m_event, "event");
  bindings.bind(m_slot, "slot");
  bindings.bind(m_assign, "assign");
  bindings.bind(m_auto, "auto");
  bindings.bind(m_x, "x");
  bindings.bind(m_y, "y");
  bindings.bind(m_preview, "preview");
  bindings.bind(m_settings, "settings");
  bindings.bind(m_status, "status");
  bindings.bind(m_buttonRow, "footer");
  bindings.bind(m_footer.at(ACCEPT), "ok");
  bindings.bind(m_footer.at(REJECT), "cancel");
  m_ready = bindings.valid();

  if (!m_ready) {
    return;
  }

  m_preview->setSizePolicy(SizePolicy::ignored());
  m_add->clicked.connect([this] {
    choose();
  });
  m_slot->setRange(1, MergeEventSlots::MAX_MANUAL_SLOT);
  m_event->setSizePolicy(SizePolicy::ignored());
  m_event->clicked.connect([this] {
    ObjectPicker::Objects choices;
    for (const auto& entry : m_events) {
      choices.emplace(entry.destination, entry.label);
    }

    m_choosingEvent = true;
    m_picker.open(tr("Merged event IDs"), std::move(choices), m_selectedSlot, false);
  });
  m_assign->clicked.connect([this] {
    assignSlot(m_slot->previewValue());
  });
  m_auto->clicked.connect([this] {
    assignSlot(0);
  });
  m_picker.accepted.connect([this] {
    if (m_choosingEvent) {
      selectEvent(m_picker.selectedId());
      return;
    }

    if (add(m_picker.selectedId())) {
      m_add->setFocused(false);
      m_list->setFocused(true);
    }
  });

  m_remove->clicked.connect([this] {
    remove();
  });
  m_list->rowSelected.connect([this](int row) {
    select(row);
  });
  m_name->textChanged.connect([this](auto) {
    update();
  });

  for (auto* spin : {m_x, m_y}) {
    spin->valueChanged.connect([this](int) {
      if (!m_syncing) {
        previewOffset();
      }
    });
  }

  m_footer.at(ACCEPT)->clicked.connect([this] {
    confirm();
  });
  m_footer.at(REJECT)->clicked.connect([this] {
    reject();
  });
  finished.connect([this](DialogCode) {
    m_document = nullptr;
    m_catalog.clear();
    m_events.clear();
    m_tiles = {};

    for (auto& part : m_parts) {
      part.tiles.reset();
    }

    m_drag.reset();
    m_tips.cancel();
    m_preview->setPressed(false);
    m_picker.setOpen(false);
  });
}

bool MergeMapsDialog::open(const Project& project, MapTreeDocument& document, int initialMapId) {
  if (!m_ready || isOpen()) {
    return false;
  }

  setTitle(tr("Merge Maps"));
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_pointer = {.x = -1, .y = -1};
  m_list->clearHover();
  m_list->handleScrollBarEvent({.type = render::InputEventType::FocusLost});
  m_parts.clear();
  m_zoom.reset();
  m_bounds = {};
  m_list->clear();
  m_document = &document;
  m_catalog.clear();

  for (const auto& map : project.maps) {
    if (document.info(map.id) != nullptr) {
      m_catalog.emplace(map.id, map.name);
    }
  }

  m_name->setText(tr("Merged Map"));

  if (m_catalog.empty() || (initialMapId != 0 && !add(initialMapId))) {
    m_document = nullptr;
    return false;
  }

  if (initialMapId == 0) {
    refreshEvents();
    select(-1);
    update();
  }

  m_add->setFocused(m_add->isEnabled());
  setOpen(true);
  return true;
}

std::vector<MapPlacement> MergeMapsDialog::placements() const {
  std::vector<MapPlacement> result;
  result.reserve(m_parts.size());

  for (const auto& part : m_parts) {
    result.push_back(part.position);
  }

  return result;
}

std::string MergeMapsDialog::name() const {
  return m_name != nullptr ? std::string(m_name->text()) : std::string{};
}

void MergeMapsDialog::setValidator(Validator validator) {
  m_validator = std::move(validator);

  if (isOpen()) {
    update();
  }
}

void MergeMapsDialog::refreshEvents() {
  m_events.clear();
  MergeEventSlots slots;
  for (const auto& part : m_parts) {
    const auto* map = m_document->map(part.position.mapId);
    if (map == nullptr || !slots.reserve(part.position, *map)) {
      selectEvent(0);
      return;
    }
  }

  int selected{};
  for (int row = 0; row < m_list->count(); ++row) {
    const auto& position = m_parts.at(row).position;
    const auto& map = *m_document->map(position.mapId);
    for (const auto& event : rpgm::mapData::events(map)) {
      if (event.is_null()) {
        continue;
      }

      const int original = event.at("id").get<int>();
      const int destination = slots.assign(position, original);
      const auto name = event.find("name");
      const auto label = std::format("{}  /  #{:04}  {}", m_list->cellText(row, 0), original, name != event.end() && name->is_string() ? name->get<std::string>() : std::string{});
      m_events.push_back({.row = row, .original = original, .destination = destination, .label = label});
      if (row == m_list->currentRow() && selected == 0) {
        selected = destination;
      }
    }
  }

  selectEvent(selected == 0 && !m_events.empty() ? m_events.front().destination : selected);
}

void MergeMapsDialog::selectEvent(int destination) {
  const auto entry = std::ranges::find(m_events, destination, &EventSlot::destination);
  const bool enabled = entry != m_events.end();
  m_selectedSlot = enabled ? destination : 0;
  m_event->setText(enabled ? entry->label : tr("No events"));
  m_event->setToolTip(enabled ? entry->label : std::string{});
  m_event->setEnabled(enabled);
  m_slot->setEnabled(enabled);
  m_slot->setValue(enabled ? destination : 1);
  m_assign->setEnabled(enabled);
  m_auto->setEnabled(enabled && m_parts.at(entry->row).position.eventSlots.contains(entry->original));
}

void MergeMapsDialog::assignSlot(int destination) {
  const auto entry = std::ranges::find(m_events, m_selectedSlot, &EventSlot::destination);
  if (entry == m_events.end()) {
    return;
  }

  const int row = entry->row;
  const int original = entry->original;
  auto& overrides = m_parts.at(row).position.eventSlots;
  if (destination == 0) {
    overrides.erase(original);
  } else {
    const auto owner = std::ranges::find(m_events, destination, &EventSlot::destination);
    if (owner != m_events.end() && owner != entry && m_parts.at(owner->row).position.eventSlots.contains(owner->original)) {
      message(trFormat("ID {} is reserved by {}. Choose another ID or release it with Auto.", destination, owner->label));
      m_slot->setValue(m_selectedSlot);
      return;
    }

    overrides.insert_or_assign(original, destination);
  }

  refreshEvents();
  const auto result = std::ranges::find_if(m_events, [row, original](const auto& item) {
    return item.row == row && item.original == original;
  });
  if (result != m_events.end()) {
    selectEvent(result->destination);
  }

  update();
}

void MergeMapsDialog::choose() {
  auto choices = m_catalog;

  for (const auto& part : m_parts) {
    choices.erase(part.position.mapId);
  }

  if (choices.empty()) {
    return;
  }

  update();
  m_choosingEvent = false;
  const int first = choices.begin()->first;
  m_picker.open(tr("Add Map"), std::move(choices), first, false);
}

bool MergeMapsDialog::add(int id) {
  if (m_document == nullptr || !m_catalog.contains(id) || std::ranges::any_of(m_parts, [id](const Part& part) {
        return part.position.mapId == id;
      })) {
    return false;
  }

  const auto* map = m_document->map(id);

  if (map == nullptr) {
    message(trFormat("Could not load map {}.", id));
    return false;
  }

  const int tileset = map->at("tilesetId").get<int>();

  if (m_parts.empty()) {
    MapState state;

    if (!m_document->load(state, id)) {
      message(trFormat("Could not load the tileset for map {}.", id));
      return false;
    }

    m_tiles = std::move(state.tiles);
    m_tileset = tileset;
  } else if (tileset != m_tileset) {
    message(trFormat("Map {} uses tileset {}. Choose a map with tileset {}.", id, tileset, m_tileset));
    return false;
  }

  const int width = map->at("width").get<int>();
  const int height = map->at("height").get<int>();
  const auto position = m_bounds.adjacent(id, width, height, {.minimum = m_x->minimum(), .maximum = m_x->maximum()}, {.minimum = m_y->minimum(), .maximum = m_y->maximum()});

  m_zoom.reset();
  MergeTilePreview image(m_tiles, width, height, map->at("data").get<std::vector<int>>());
  m_parts.push_back({.position = position, .width = width, .height = height, .badge = std::format("{:04}", id), .tiles = std::move(image)});
  m_list->addItem(std::format("{}  {}", m_parts.back().badge, m_catalog.at(id)));
  m_list->setCurrentRow(m_list->count() - 1);
  refreshEvents();
  update();
  return true;
}

void MergeMapsDialog::remove() {
  const int row = m_list->currentRow();

  if (row < 0) {
    return;
  }

  m_zoom.reset();
  m_parts.erase(m_parts.begin() + row);

  if (m_parts.empty()) {
    m_tiles = {};
  }

  m_list->clear();

  for (const auto& part : m_parts) {
    const int id = part.position.mapId;
    m_list->addItem(std::format("{}  {}", part.badge, m_catalog.at(id)));
  }

  m_list->setCurrentRow(util::min(row, m_list->count() - 1));
  refreshEvents();
  update();
}

void MergeMapsDialog::select(int row) {
  m_remove->setEnabled(row >= 0);
  m_x->setEnabled(row >= 0);
  m_y->setEnabled(row >= 0);
  m_syncing = true;
  m_x->setValue(row >= 0 ? m_parts.at(row).position.x : 0);
  m_y->setValue(row >= 0 ? m_parts.at(row).position.y : 0);
  m_syncing = false;
}

void MergeMapsDialog::moveTo(int column, int rowOffset) {
  m_syncing = true;
  m_x->setValue(column);
  m_y->setValue(rowOffset);
  m_syncing = false;
  previewOffset();
}

void MergeMapsDialog::previewOffset() {
  const int row = m_list->currentRow();

  if (row < 0) {
    return;
  }

  auto& position = m_parts.at(row).position;
  const int column = m_x->previewValue();
  const int rowOffset = m_y->previewValue();

  if (column == position.x && rowOffset == position.y) {
    return;
  }

  position.x = column;
  position.y = rowOffset;
  update();
}

void MergeMapsDialog::message(std::string text) {
  m_status->setToolTip(text);
  m_status->setText(std::move(text));
}

void MergeMapsDialog::update() {
  m_warning.clear();
  m_bounds = {};
  bool overlap = false;

  for (auto it = m_parts.begin(); it != m_parts.end(); ++it) {
    const auto bounds = it->bounds();
    m_bounds.include(bounds);
    it->overlaps = false;
    for (auto other = m_parts.begin(); other != it; ++other) {
      if (bounds.overlaps(other->bounds())) {
        overlap = true;
        it->overlaps = true;
        other->overlaps = true;
      }
    }
  }

  m_add->setEnabled(m_parts.size() < m_catalog.size());
  m_dimensions->setText(trFormat("{} × {} tiles", m_bounds.width, m_bounds.height));
  m_settings->setText(m_parts.empty() ? tr("The first map supplies the tileset and map settings.") : trFormat("Settings and tileset {} from {}", m_tileset, m_list->cellText(0, 0)));
  m_settings->setToolTip(std::string(m_settings->text()));
  std::string issue;

  if (m_parts.size() < 2) {
    issue = tr("Add at least two maps to merge.");
  } else if (overlap) {
    issue = tr("Maps overlap. Drag them apart or change the offsets.");
  } else if (!m_bounds.fits()) {
    issue = tr("The merged map must fit within 256 × 256 tiles.");
  } else if (m_name->text().find_first_not_of(" \t\r\n") == std::string_view::npos) {
    issue = tr("Enter a name for the merged map.");
  }

  m_footer.at(ACCEPT)->setEnabled(issue.empty());
  message(issue.empty() ? tr("Drag to align maps. Scroll over the preview to zoom. Use the arrow keys to move one tile.") : std::move(issue));
}

void MergeMapsDialog::confirm() {
  if (!m_footer.at(ACCEPT)->isEnabled()) {
    return;
  }

  if (m_selectedSlot > 0 && m_slot->previewValue() != m_selectedSlot) {
    const int requested = m_slot->previewValue();
    assignSlot(requested);
    if (m_selectedSlot != requested) {
      return;
    }
  }

  std::string notice;

  if (m_validator && !m_validator(placements(), name(), notice)) {
    update();
    message(notice.empty() ? tr("These maps cannot be merged.") : std::move(notice));
    return;
  }

  if (!notice.empty() && notice != m_warning) {
    m_warning = std::move(notice);
    m_settings->setText(m_warning);
    m_settings->setToolTip(m_warning);
    message(tr("Press OK again to continue, or Cancel to keep these maps separate."));
    return;
  }

  accept();
}

void MergeMapsDialog::layout(Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {.width = 796, .height = 584});
  placeControls();
}

void MergeMapsDialog::placeControls() {
#if __has_include("glacier/core/LayoutDirection.hpp")

  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    // A drag stores its starting viewport. Moving that viewport cancels the gesture.
    handleDrag({.type = render::InputEventType::KeyEscape});
    m_pointer = {.x = -1, .y = -1};
    m_list->clearHover();
    m_list->handleScrollBarEvent({.type = render::InputEventType::FocusLost});
    m_form->handleEvent({.type = render::InputEventType::MouseLeave});
    m_tips.cancel();
  }

  m_picker.setLayoutDirection(layoutDirection());
#endif

  m_form->setGeometry(contentsRect().inset(Margins::uniform(10)));
  m_box.layout(m_buttonRow->geometry(), m_footer);
}

Rect MergeMapsDialog::View::rect(const Part& part) const {
  return {
      .x = origin.x + (static_cast<float>(part.position.x) * tile),
      .y = origin.y + (static_cast<float>(part.position.y) * tile),
      .width = static_cast<float>(part.width) * tile,
      .height = static_cast<float>(part.height) * tile,
  };
}

MergeMapsDialog::View MergeMapsDialog::view() const {
  // Refit only after the drop. Moving the origin during a drag would shift the
  // other maps underneath the pointer, especially across negative coordinates.

  if (m_drag) {
    return m_drag->view;
  }

  if (m_zoom) {
    return {.origin = m_preview->geometry().pos() + m_zoom->origin, .tile = m_zoom->tile};
  }

  const auto area = m_preview->geometry();
  const auto width = static_cast<float>(m_bounds.width);
  const auto height = static_cast<float>(m_bounds.height);
  const float tile = util::min(MAX_TILE_SIZE, util::min(area.width / (width + 4), area.height / (height + 4)));
  const float left = area.x + ((area.width - (width * tile)) / 2) - (static_cast<float>(m_bounds.left) * tile);
  const float top = area.y + ((area.height - (height * tile)) / 2) - (static_cast<float>(m_bounds.top) * tile);
  return {.origin = {.x = left, .y = top}, .tile = tile};
}

int MergeMapsDialog::hit(Vec2 point) const {
  if (!m_preview->geometry().contains(point)) {
    return -1;
  }

  const auto frame = view();

  if (frame.tile <= 0) {
    return -1;
  }

  const int selected = m_list->currentRow();

  if (selected >= 0 && frame.rect(m_parts.at(selected)).contains(point)) {
    return selected;
  }

  int nearby = -1;

  for (int row = static_cast<int>(m_parts.size()) - 1; row >= 0; --row) {
    const auto rect = frame.rect(m_parts.at(row));

    if (rect.contains(point)) {
      return row;
    }

    const float dx = util::max(0.F, MIN_HIT_SIZE - rect.width) / 2;
    const float dy = util::max(0.F, MIN_HIT_SIZE - rect.height) / 2;

    if (nearby < 0 && rect.inset({.left = -dx, .top = -dy, .right = -dx, .bottom = -dy}).contains(point)) {
      nearby = row;
    }
  }

  return nearby;
}

bool MergeMapsDialog::handleDrag(const render::InputEvent& event) {
  using enum render::InputEventType;

  if (!m_drag) {
    if (event.type != MouseDown || event.button != 1 || !m_preview->geometry().contains(m_pointer)) {
      return false;
    }

    FocusChain(*m_form).handleEvent(event);
    const int row = hit(m_pointer);

    if (row >= 0) {
      m_list->setCurrentRow(row);
      m_drag = Drag{.view = view(), .start = m_pointer, .original = m_parts.at(row).position};
      m_preview->setPressed(true);
    }

    return true;
  }

  const auto& start = m_drag->original;

  if (event.type == KeyEscape || event.type == FocusLost || (event.type == MouseMove && event.leftButtonHeld == false)) {
    moveTo(start.x, start.y);
  } else if (event.type == MouseMove || (event.type == MouseUp && event.button == 1)) {
    const auto delta = m_pointer - m_drag->start;
    moveTo(start.x + static_cast<int>(std::round(delta.x / m_drag->view.tile)), start.y + static_cast<int>(std::round(delta.y / m_drag->view.tile)));

    if (event.type == MouseMove) {
      return true;
    }
  } else {
    return true;
  }

  m_drag.reset();
  m_preview->setPressed(false);
  return event.type != FocusLost;
}

void MergeMapsDialog::handle(const render::InputEvent& event, Rect area) {
  using enum render::InputEventType;

  if (!isOpen()) {
    return;
  }

#if __has_include("glacier/core/LayoutDirection.hpp")

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }
#endif

  if (m_picker.handle(event)) {
    return;
  }

  m_tips.handleEvent(event);

  if (event.type == MouseDown || event.type == MouseMove || event.type == MouseUp) {
    m_pointer = {.x = event.x, .y = event.y};
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    m_pointer = {.x = -1, .y = -1};
    m_list->clearHover();
  }

  if (handleDrag(event) || handleViewScrollBars(event, {m_list})) {
    return;
  }

  if (handleMove(event, area)) {
    placeControls();
    return;
  }

  if (event.type == KeyEscape) {
    for (auto* spin : {m_x, m_y, m_slot}) {
      if (spin->isFocused() && spin->handleEvent(event)) {
        previewOffset();
        return;
      }
    }

    reject();
    return;
  }

  if (event.type == MouseMove) {
    m_list->handleMouseMove(m_pointer);
    const int row = m_list->hoveredRow();

    if (row >= 0) {
      const auto& part = m_parts.at(row);
      m_list->setToolTip(trFormat("{} ({} × {})", m_list->cellText(row, 0), part.width, part.height));
    } else {
      m_list->setToolTip({});
    }
  }

  if (event.type == MouseWheel && event.y != 0 && m_preview->geometry().contains(m_pointer) && !m_parts.empty()) {
    const auto current = view();
    m_zoom.reset();
    const auto fit = view();
    const auto tile = util::min(static_cast<float>(m_tiles.tileSize), current.tile * std::pow(ZOOM_FACTOR, event.y));
    if (tile > fit.tile && current.tile > 0) {
      const auto delta = m_pointer - current.origin;
      const float ratio = tile / current.tile;
      const Vec2 origin = m_pointer - m_preview->geometry().pos();
      m_zoom = View{.origin = {.x = origin.x - (delta.x * ratio), .y = origin.y - (delta.y * ratio)}, .tile = tile};
    }

    return;
  }

  if (event.type == MouseWheel && m_list->handleWheel(event.y, m_pointer)) {
    return;
  }

  if (event.type == MouseDown && event.button == 1 && m_list->geometry().contains(m_pointer)) {
    FocusChain(*m_form).handleEvent(event);
    m_list->handleClick(m_pointer);
    return;
  }

  if ((m_list->isFocused() || m_preview->isFocused()) && event.type == KeyDelete) {
    remove();
    return;
  }

  if (m_preview->isFocused() && m_list->currentRow() >= 0) {
    const int dx = static_cast<int>(event.type == KeyRight) - static_cast<int>(event.type == KeyLeft);
    const int dy = static_cast<int>(event.type == KeyDown) - static_cast<int>(event.type == KeyUp);

    if (dx != 0 || dy != 0) {
      moveTo(m_x->value() + dx, m_y->value() + dy);
      return;
    }
  }

  glacier::SpinBox* entering = nullptr;

  if (event.type == MouseDown && event.button == 1) {
    for (auto* spin : {m_x, m_y, m_slot}) {
      if (!spin->isFocused() && spin->geometry().contains(m_pointer) && !spin->minusButtonRect().contains(m_pointer) && !spin->plusButtonRect().contains(m_pointer)) {
        entering = spin;
      }
    }
  }

  const bool editingSlot = m_slot->isFocused();
  const bool editing = m_x->isFocused() || m_y->isFocused();
  const bool handled = m_form->handleEvent(event);

  if (entering != nullptr && entering->isFocused()) {
    entering->handleEvent({.type = KeySelectAll, .control = true});
  }

  if (editing && handled) {
    previewOffset();
  }

  if (event.type == KeyEnter && editingSlot) {
    assignSlot(m_slot->previewValue());
  } else if (event.type == KeyEnter && (!handled || editing)) {
    confirm();
  }
}

void MergeMapsDialog::paintPreview(render::Renderer& renderer, const Theme& theme) {
  const auto area = m_preview->geometry();
  const auto frame = view();

  if (area.width <= 0 || area.height <= 0 || frame.tile <= 0) {
    return;
  }

  const auto& palette = theme.palette;
  const auto border = m_preview->isFocused() ? palette.focusBorder.value_or(palette.accent) : palette.border;
  const auto style = m_preview->styled(
      theme, "Label",
      {.foreground = palette.viewText.value_or(palette.textPrimary), .background = palette.base, .border = border, .borderWidth = theme.metrics.borderWidth, .radius = theme.metrics.cornerRadius});
  renderer.drawRect(area, style.background, style.border, style.radius, style.borderWidth);
  renderer.pushClipRect(area.inset(Margins::uniform(style.borderWidth)));
  float spacing = frame.tile;

  while (spacing < MIN_GRID_WIDTH) {
    spacing *= 4;
  }

  auto grid = style.foreground;
  grid.a *= .08F;

  const float left = area.x + std::fmod(frame.origin.x - area.x, spacing);
  const float top = area.y + std::fmod(frame.origin.y - area.y, spacing);
  const auto columns = static_cast<int>(std::ceil((area.right() - left) / spacing));
  const auto rows = static_cast<int>(std::ceil((area.bottom() - top) / spacing));

  for (int column = 0; column < columns; ++column) {
    const float line = left + (static_cast<float>(column) * spacing);
    renderer.drawLine({.x = line, .y = area.y}, {.x = line, .y = area.bottom()}, grid, 1);
  }

  for (int row = 0; row < rows; ++row) {
    const float line = top + (static_cast<float>(row) * spacing);
    renderer.drawLine({.x = area.x, .y = line}, {.x = area.right(), .y = line}, grid, 1);
  }

  const int selected = m_list->currentRow();
  const int hovered = m_drag ? selected : hit(m_pointer);

  if (hovered >= 0 && !m_picker.isOpen()) {
    renderer.requestCursor(m_drag ? Cursor::Shape::Move : Cursor::Shape::Pointer);
  }

  const auto paint = [&](int row) {
    auto& part = m_parts.at(row);
    const auto rect = frame.rect(part);
    if (rect.right() <= area.x || rect.x >= area.right() || rect.bottom() <= area.y || rect.y >= area.bottom()) {
      return;
    }

    const bool active = row == selected;
    const bool dragging = active && m_drag;
    const bool hover = row == hovered;
    auto edge = hover ? palette.hoverBorder.value_or(palette.accentHover) : palette.border;
    float weight = hover ? 2.F : 1.F;
    if (active || part.overlaps) {
      edge = active ? palette.accent : palette.danger;
      weight = 2.F;
    }

    if (dragging) {
      edge = palette.accentHover;
      weight = 3.F;
    }

    if (part.overlaps) {
      edge = palette.danger;
    }

    renderer.drawRectFilled(rect, palette.surface);
    if (part.tiles) {
      part.tiles->draw(renderer, m_tiles, rect, area, frame.tile, dragging ? .84F : 1.F);
    }

    if (frame.tile >= MIN_GRID_WIDTH) {
      auto line = style.foreground;
      line.a *= .17F;
      const int firstColumn = util::max(1, static_cast<int>(std::ceil((area.x - rect.x) / frame.tile)));
      const int firstRow = util::max(1, static_cast<int>(std::ceil((area.y - rect.y) / frame.tile)));
      for (int column = firstColumn; column < part.width; ++column) {
        const float lineX = rect.x + (static_cast<float>(column) * frame.tile);
        if (lineX >= area.right()) {
          break;
        }

        renderer.drawLine({.x = lineX, .y = rect.y}, {.x = lineX, .y = rect.bottom()}, line, 1);
      }

      for (int row = firstRow; row < part.height; ++row) {
        const float lineY = rect.y + (static_cast<float>(row) * frame.tile);
        if (lineY >= area.bottom()) {
          break;
        }

        renderer.drawLine({.x = rect.x, .y = lineY}, {.x = rect.right(), .y = lineY}, line, 1);
      }
    }

    if (hover || part.overlaps) {
      auto tint = edge;
      tint.a *= dragging ? .22F : .12F;
      renderer.drawRectFilled(rect, tint);
    }

    if (!part.overlaps) {
      weight = 1.F;
      edge.a *= active ? .9F : .55F;
    }

    renderer.drawRectBorder(rect, edge, util::min(weight, util::min(rect.width, rect.height) * .5F));
    const auto& id = part.badge;
    const auto size = renderer.measureText(id);

    if (!m_zoom && !dragging && rect.width >= size.width + 20 && rect.height >= size.height + 16) {
      const Rect badge{.x = rect.x + 5, .y = rect.y + 5, .width = size.width + 10, .height = size.height + 6};
      renderer.drawRectFilled(badge, active ? palette.accent : style.background, 3);
      renderer.drawCenteredText(badge, id, active ? palette.accentText : style.foreground);
    }
  };

  for (int row = 0; std::cmp_less(row, m_parts.size()); ++row) {
    if (row != selected) {
      paint(row);
    }
  }

  if (selected >= 0) {
    paint(selected);
  }

  renderer.popClipRect();
}

void MergeMapsDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen()) {
    return;
  }

#if __has_include("glacier/core/LayoutDirection.hpp")

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }
#endif

  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38F));
  Dialog::render(renderer, theme);
  paintPreview(renderer, theme);

  if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  } else {
    m_tips.track(*m_form);
    m_tips.render(renderer, theme, renderer.currentClipRect());
  }
}
} // namespace editor
