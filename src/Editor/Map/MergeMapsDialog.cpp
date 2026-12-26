#include "Editor/Map/MergeMapsDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/MapTreeDocument.hpp"
#include "Editor/Map/MergeMapsDialog.ui.hpp"
#include "Editor/Project/Project.hpp"

#include "Database/MapData.hpp"
#include "Editor/Map/MapPlacement.hpp"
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
#include <string>
#include <vector>
#if __has_include("glacier/core/LayoutDirection.hpp")
#include "glacier/core/LayoutDirection.hpp"
#endif

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <string_view>
#include <system_error>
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
constexpr int MAX_DIMENSION = rpgm::mapData::STANDARD_SIDE;
constexpr int THUMBNAIL_SIZE = 512;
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
  m_picker.accepted.connect([this] {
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
        moveTo(m_x->value(), m_y->value());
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
    m_tiles = {};

    for (auto& part : m_parts) {
      part.thumbnail = {};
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
  m_digits.clear();
  m_parts.clear();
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

void MergeMapsDialog::choose() {
  auto choices = m_catalog;

  for (const auto& part : m_parts) {
    choices.erase(part.position.mapId);
  }

  if (choices.empty()) {
    return;
  }

  update();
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
  MapPlacement position{.mapId = id};

  if (!m_parts.empty()) {
    const bool below = m_bounds.width + width > MAX_DIMENSION && m_bounds.height + height <= MAX_DIMENSION;
    position.x = util::min(m_x->maximum(), m_bounds.left + (below ? 0 : m_bounds.width));
    position.y = util::min(m_y->maximum(), m_bounds.top + (below ? m_bounds.height : 0));
  }

  const auto data = map->at("data").get<std::vector<int>>();
  auto image = m_tiles.thumbnail(width, height, data, THUMBNAIL_SIZE);
  m_parts.push_back({.position = position, .width = width, .height = height, .badge = std::format("{:04}", id), .thumbnail = std::move(image)});
  m_list->addItem(std::format("{}  {}", m_parts.back().badge, m_catalog.at(id)));
  m_list->setCurrentRow(m_list->count() - 1);
  update();
  return true;
}

void MergeMapsDialog::remove() {
  const int row = m_list->currentRow();

  if (row < 0) {
    return;
  }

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
  update();
}

void MergeMapsDialog::select(int row) {
  m_digits.clear();
  m_remove->setEnabled(row >= 0);
  m_x->setEnabled(row >= 0);
  m_y->setEnabled(row >= 0);
  m_syncing = true;
  m_x->setValue(row >= 0 ? m_parts.at(row).position.x : 0);
  m_y->setValue(row >= 0 ? m_parts.at(row).position.y : 0);
  m_syncing = false;
}

void MergeMapsDialog::moveTo(int column, int rowOffset) {
  const int row = m_list->currentRow();

  if (row < 0) {
    return;
  }

  auto& position = m_parts.at(row).position;
  column = util::clamp(column, m_x->minimum(), m_x->maximum());
  rowOffset = util::clamp(rowOffset, m_y->minimum(), m_y->maximum());

  if (column == position.x && rowOffset == position.y) {
    return;
  }

  position.x = column;
  position.y = rowOffset;
  m_syncing = true;
  m_x->setValue(column);
  m_y->setValue(rowOffset);
  m_syncing = false;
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

  if (!m_parts.empty()) {
    int left = m_parts.front().position.x;
    int top = m_parts.front().position.y;
    int right = left;
    int bottom = top;

    for (auto it = m_parts.begin(); it != m_parts.end(); ++it) {
      const auto& position = it->position;
      left = util::min(left, position.x);
      top = util::min(top, position.y);
      right = util::max(right, position.x + it->width);
      bottom = util::max(bottom, position.y + it->height);
      it->overlaps = false;

      for (auto other = m_parts.begin(); other != it; ++other) {
        const auto& prior = other->position;

        if (position.x < prior.x + other->width && prior.x < position.x + it->width && position.y < prior.y + other->height && prior.y < position.y + it->height) {
          overlap = true;
          it->overlaps = true;
          other->overlaps = true;
        }
      }
    }

    m_bounds = {.left = left, .top = top, .width = right - left, .height = bottom - top};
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
  } else if (m_bounds.width > MAX_DIMENSION || m_bounds.height > MAX_DIMENSION) {
    issue = tr("The merged map must fit within 256 × 256 tiles.");
  } else if (m_name->text().find_first_not_of(" \t\r\n") == std::string_view::npos) {
    issue = tr("Enter a name for the merged map.");
  }

  m_footer.at(ACCEPT)->setEnabled(issue.empty());
  message(issue.empty() ? tr("Drag maps to position them or use the X and Y offsets.") : std::move(issue));
}

void MergeMapsDialog::confirm() {
  if (!m_footer.at(ACCEPT)->isEnabled()) {
    return;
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
    m_digits.clear();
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

bool MergeMapsDialog::editOffset(const render::InputEvent& event) {
  using enum render::InputEventType;
  auto* spin = m_x->isFocused() ? m_x : m_y;

  if (!spin->isFocused() || !spin->isEnabled()) {
    return false;
  }

  if (event.type == KeyDelete) {
    m_digits.clear();
    spin->setValue(0);
    return true;
  }

  auto next = m_digits;

  if (event.type == TextInput) {
    next += event.text;
  } else if (event.type == KeyBackspace) {
    if (next.empty()) {
      next = std::to_string(spin->value());
    }

    next.pop_back();
  } else {
    return false;
  }

  int value{};

  if (!next.empty() && next != "-") {
    const auto result = std::from_chars(next.data(), next.data() + next.size(), value);

    if (result.ec != std::errc{} || result.ptr != next.data() + next.size() || value < spin->minimum() || value > spin->maximum()) {
      return true;
    }
  }

  m_digits = std::move(next);
  spin->setValue(value);
  return true;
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

  if (event.type != TextInput && event.type != KeyBackspace && event.type != MouseMove) {
    m_digits.clear();
  }

  if (handleDrag(event) || handleViewScrollBars(event, {m_list})) {
    return;
  }

  if (handleMove(event, area)) {
    placeControls();
    return;
  }

  if (event.type == KeyEscape) {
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

  if (editOffset(event)) {
    return;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter) {
    confirm();
  }
}

void MergeMapsDialog::paintPreview(render::Renderer& renderer, const Theme& theme) const {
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
    const auto& part = m_parts.at(row);
    const auto rect = frame.rect(part);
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
    renderer.drawImage(rect, part.thumbnail, dragging ? .78F : 1.F);

    if (hover || part.overlaps) {
      auto tint = edge;
      tint.a *= dragging ? .22F : .12F;
      renderer.drawRectFilled(rect, tint);
    }

    renderer.drawRectBorder(rect, edge, util::min(weight, util::min(rect.width, rect.height) * .5F));
    const auto& id = part.badge;
    const auto size = renderer.measureText(id);

    if (rect.width >= size.width + 20 && rect.height >= size.height + 16) {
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
