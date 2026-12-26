#include "Editor/Debug/DebugMap.hpp"
#include "Editor/Debug/DebugForm.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Debug/DebugMap.ui.hpp"
#endif
#include "Editor/Debug/DebugValue.hpp"

#include "glacier/core/ClipboardManager.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/Glacier.hpp"
#include <algorithm>
#include <cmath>
#include <format>

namespace editor {
namespace {
using Json = nlohmann::json;

const Json& field(const Json& object, const char* key) {
  static const Json empty;
  const auto it = object.find(key);
  return it == object.end() ? empty : *it;
}

std::string text(const Json& object, const char* key) {
  const auto& item = field(object, key);
  return item.is_string() ? item.get<std::string>() : std::string{};
}

float number(const Json& object, const char* key, float fallback = 0) {
  const auto& value = field(object, key);
  if (!value.is_number()) {
    return fallback;
  }

  const auto n = value.get<double>();
  return n >= -1000000 && n <= 1000000 ? static_cast<float>(n) : fallback;
}

int integer(const Json& object, const char* key, int fallback = 0) {
  const float n = number(object, key, static_cast<float>(fallback));
  return glacier::util::floor(n) == n ? static_cast<int>(n) : fallback;
}

struct Event {
  int id;
  int page;
  std::string name;
  std::string image;
  glacier::Vec2 position;
  bool erased;
  bool running;
};

struct Property {
  std::string path;
  Json value;
};
} // namespace

struct DebugMap::Impl {
  explicit Impl(glacier::Widget& owner)
  : form(owner) {}

  debug::DebugForm form;
  int id{};
  int width{};
  int height{};
  int direction{};
  int selected{};
  std::string mapName;
  std::string title;
  std::string tiles;
  std::vector<Event> events;
  glacier::Vec2 player{};
  glacier::Vec2 pointer{-1, -1};
  glacier::Vec2 origin{};
  glacier::Vec2 scroll{};
  glacier::Vec2 press{};
  glacier::Rect view{};
  float tile = 48;
  float zoom{};
  int panButton{};
  int pressedEvent{};
  bool syncing{};
  bool editing{};
  glacier::PushButton* minus{};
  glacier::PushButton* plus{};
  glacier::PushButton* fit{};
  glacier::PushButton* actual{};
  glacier::PushButton* close{};
  glacier::PushButton* apply{};
  glacier::CheckBox* follow{};
  glacier::Slider* slider{};
  glacier::TableView* table{};
  glacier::LineEdit* edit{};
  glacier::Label* info{};
  glacier::Label* percent{};
  glacier::Label* caption{};
  glacier::Widget* selection{};
  glacier::Widget* editRow{};
  std::vector<Property> properties;
  glacier::ScopedConnection language;

  const Event* hit() const {
    if (!view.contains(pointer)) {
      return nullptr;
    }

    for (auto it = events.rbegin(); it != events.rend(); ++it) {
      const auto p = it->position;
      if (glacier::Rect{origin.x + p.x * tile, origin.y + p.y * tile, tile, tile}.contains(pointer)) {
        return &*it;
      }
    }

    return nullptr;
  }

  void place() {
    if (!width || !height) {
      return;
    }

    tile = zoom > 0 ? zoom : glacier::util::clamp(glacier::util::floor(glacier::util::min(view.width / width, view.height / height)), 2.f, 48.f);
    const float dx = width * tile - view.width;
    const float dy = height * tile - view.height;
    if (follow->isChecked()) {
      scroll = {(player.x + .5f) * tile - view.width * .5f, (player.y + .5f) * tile - view.height * .5f};
    }

    scroll.x = glacier::util::clamp(scroll.x, 0.f, glacier::util::max(0.f, dx));
    scroll.y = glacier::util::clamp(scroll.y, 0.f, glacier::util::max(0.f, dy));
    origin = {view.x - glacier::util::min(0.f, dx * .5f) - scroll.x, view.y - glacier::util::min(0.f, dy * .5f) - scroll.y};
    syncing = true;
    slider->setValue(std::log(glacier::util::max(4.f, tile)));
    syncing = false;
    percent->setText(std::format("{:.0f}%", tile * 100.f / 48.f));
    follow->setEnabled(zoom > 0);
    minus->setEnabled(tile > 4);
    plus->setEnabled(tile < 384);
  }

  void scale(float target, glacier::Vec2 anchor) {
    zoom = target > 0 ? glacier::util::clamp(target, 4.f, 384.f) : 0.f;
    if (!zoom) {
      follow->setChecked(false);
      scroll = {};
    } else {
      const auto local = anchor - origin;
      scroll = {local.x * zoom / tile - anchor.x + view.x, local.y * zoom / tile - anchor.y + view.y};
    }

    place();
  }

  void refreshTitle() {
    title = glacier::trFormat("{:03} {}   {} × {}   {} events", id, mapName, width, height, events.size());
  }

  void labels() {
    refreshTitle();
    info->setText(id ? title : glacier::tr("Waiting for a map…"));
    if (auto event = std::ranges::find(events, selected, &Event::id); event != events.end()) {
      caption->setText(glacier::trFormat("Event {}: {}", event->id, event->name));
    }

    const int row = table->selectedRow();
    const bool toggle = row >= 0 && row < int(properties.size()) && properties[row].value.is_boolean();
    apply->setText(toggle ? glacier::tr("Toggle") : glacier::tr("Apply"));
    table->setHeaders({glacier::tr("Name"), glacier::tr("Value")});
  }

  void choose(int row) {
    if (syncing) {
      return;
    }

    const bool valid = row >= 0 && row < static_cast<int>(properties.size());
    const bool editable = valid && debug::editable(properties[row].value);
    const bool toggle = editable && properties[row].value.is_boolean();
    edit->setEnabled(editable && !toggle);
    apply->setEnabled(editable);
    apply->setText(toggle ? glacier::tr("Toggle") : glacier::tr("Apply"));
    edit->setText(editable ? (properties[row].value.is_string() ? properties[row].value.get<std::string>() : properties[row].value.dump()) : "");
    editing = false;
  }

  void append(const Json& object, const std::string& path, const std::string& name, int depth) {
    if (depth > 12 || properties.size() >= 4096) {
      return;
    }

    if (!object.is_structured() || object.contains("__type") || object.contains("__ref")) {
      table->addRow({name, object.dump()});
      debug::colorize(*table, table->rowCount() - 1, 1, object);
      properties.push_back({path, object});
      return;
    }

    for (const auto& [key, value] : object.items()) {
      if (key == "__class" || key == "__proto__" || key == "constructor" || key == "prototype") {
        continue;
      }

      const auto suffix = object.is_array() ? "[" + key + "]" : "[" + Json(key).dump() + "]";
      const auto label = object.is_array() ? name + suffix : name.empty() ? key : name + "." + key;
      append(value, path + suffix, label, depth + 1);
      if (properties.size() >= 4096) {
        break;
      }
    }
  }
};

DebugMap::DebugMap(glacier::Widget* parent)
: glacier::Widget(parent)
, m(std::make_unique<Impl>(*this)) {
  auto& form = m->form;
#if ORE_COMPILE_LAYOUTS
  form.load(glacier::generated::DEBUG_MAP);
#else
  form.load(":/assets/layouts/DebugMap.json");
#endif

  m->selection = form.get<glacier::Widget>("selection");
  m->editRow = form.get<glacier::Widget>("editRow");
  auto button = [&](const char* id, auto action) {
    auto* control = form.get<glacier::PushButton>(id);
    control->clicked.connect(action);
    return control;
  };

  m->info = form.get<glacier::Label>("info");
  m->minus = button("zoomOut", [this] {
    m->scale(m->tile / 1.25f, glacier::util::rectCenter(m->view));
  });

  m->slider = form.get<glacier::Slider>("zoom");
  m->slider->setRange(std::log(4.f), std::log(384.f));
  m->slider->setValue(std::log(48.f));
  m->slider->setSingleStep(std::log(1.25f));
  m->slider->valueChanged.connect([this](float value) {
    if (!m->syncing) {
      m->scale(std::exp(value), glacier::util::rectCenter(m->view));
    }
  });

  m->percent = form.get<glacier::Label>("percent");
  m->plus = button("zoomIn", [this] {
    m->scale(m->tile * 1.25f, glacier::util::rectCenter(m->view));
  });

  m->fit = button("fit", [this] {
    m->scale(0, {});
  });

  m->actual = button("actual", [this] {
    m->scale(48, glacier::util::rectCenter(m->view));
  });

  m->follow = form.get<glacier::CheckBox>("follow");
  m->follow->toggled.connect([this](bool) {
    m->place();
  });

  m->caption = form.get<glacier::Label>("caption");
  m->close = button("deselect", [this] {
    selectEvent(0);
  });

  m->table = form.get<glacier::TableView>("eventProperties");
  m->edit = form.get<glacier::LineEdit>("eventValue");
  m->edit->textChanged.connect([this](auto) {
    m->editing = true;
  });

  m->apply = button("applyEvent", [this] {
    const int row = m->table->selectedRow();
    if (row < 0 || row >= static_cast<int>(m->properties.size())) {
      return;
    }

    const auto& prop = m->properties[row];
    const auto value = debug::edited(prop.value, m->edit->text());
    if (value.is_null()) {
      m->caption->setText(glacier::tr("Enter a valid number."));
      return;
    }

    const auto event = std::ranges::find(m->events, m->selected, &Event::id);
    if (event != m->events.end()) {
      m->caption->setText(glacier::trFormat("Event {}: {}", event->id, event->name));
    }

    m->editing = false;
    valueEdited.emit(prop.path, value);
  });

  m->table->rowSelected.connect([this](int row) {
    m->choose(row);
  });

  m->language = glacier::translations().changed.connectScoped([this] {
    m->labels();
  });

  m->labels();
  clear();
  form.arrange([this](const glacier::Rect& r) {
    const bool hasMap = m->id > 0;
    const float k = glacier::util::clamp(r.width / 490.f, 0.f, 1.f);
    m->info->setGeometry({r.x, r.y, r.width, 24});
    float x = r.x;
    auto tool = [&](glacier::Widget* item, float w) {
      item->setVisible(hasMap);
      item->setGeometry({x, r.y + 26, w * k, 28});
      x += (w + 4) * k;
    };

    tool(m->minus, 30);
    tool(m->slider, 112);
    tool(m->percent, 49);
    tool(m->plus, 30);
    tool(m->fit, 46);
    tool(m->actual, 62);
    tool(m->follow, 130);
    const float details = m->selected ? glacier::util::min(glacier::util::max(0.f, r.height - 90), glacier::util::max(132.f, r.height * .38f)) : 0;
    m->view = {r.x, r.y + 58, r.width, glacier::util::max(0.f, r.height - 58 - details)};
    m->place();
    const bool show = details >= 90;
    m->selection->setVisible(show);
    m->table->setVisible(show);
    m->editRow->setVisible(show);
    m->apply->setVisible(show);
    m->close->setVisible(show);
    if (!show) {
      return;
    }

    const float y = m->view.bottom() + 3;
    m->selection->setGeometry({r.x, y, r.width, 26});
    m->table->setGeometry({r.x, y + 28, r.width, details - 64});
    m->editRow->setGeometry({r.x, r.bottom() - 29, r.width, 28});
  });
}

DebugMap::~DebugMap() = default;

int DebugMap::mapId() const {
  return m->id;
}

int DebugMap::selectedEvent() const {
  return m->selected;
}

bool DebugMap::hasPassability() const {
  return !m->tiles.empty();
}

glacier::Rect DebugMap::tileRect(float x, float y) const {
  return {m->origin.x + x * m->tile, m->origin.y + y * m->tile, m->tile, m->tile};
}

void DebugMap::clear() {
  m->id = m->width = m->height = m->pressedEvent = m->panButton = 0;
  m->events.clear();
  m->pointer = {-1, -1};
  m->tiles.clear();
  m->scale(0, {});
  m->info->setText(glacier::tr("Waiting for a map…"));
  selectEvent(0);
  setGeometry(geometry());
}

void DebugMap::setMap(const Json& snapshot) {
  const int id = integer(snapshot, "mapId");
  const int width = integer(snapshot, "width");
  const int height = integer(snapshot, "height");
  if (id <= 0 || width <= 0 || height <= 0 || width > 10000 || height > 10000) {
    clear();
    return;
  }

  const bool changed = id != m->id || width != m->width || height != m->height;
  if (changed) {
    clear();
  }

  m->id = id;
  m->width = width;
  m->height = height;
  const auto& player = field(snapshot, "player");
  m->player = {number(player, "x"), number(player, "y")};
  m->direction = integer(player, "dir", 2);
  m->events.clear();
  const auto& events = field(snapshot, "events");
  if (events.is_array()) {
    for (const auto& event : events) {
      const int eventId = integer(event, "id");
      if (eventId <= 0) {
        continue;
      }

      m->events.push_back({eventId,
                           integer(event, "page", -1),
                           text(event, "name"),
                           text(event, "image"),
                           {number(event, "rx", number(event, "x")), number(event, "ry", number(event, "y"))},
                           field(event, "erased") == true,
                           field(event, "running") == true});
    }
  }

  const auto display = text(snapshot, "displayName");
  m->mapName = text(snapshot, "name") + (display.empty() ? "" : " (“" + display + "”)");
  m->refreshTitle();
  if (changed || !m->view.contains(m->pointer)) {
    m->info->setText(m->title);
  }

  if (m->selected && std::ranges::find(m->events, m->selected, &Event::id) == m->events.end()) {
    selectEvent(0);
  }

  if (changed) {
    setGeometry(geometry());
    passabilityRequested.emit(id);
  } else {
    m->place();
  }
}

void DebugMap::setPassability(const Json& snapshot) {
  if (!m->id || integer(snapshot, "mapId") != m->id) {
    return;
  }

  auto tiles = text(snapshot, "tiles");
  if (tiles.size() == size_t(m->width) * m->height && tiles.find_first_not_of(".#") == std::string::npos) {
    m->tiles = std::move(tiles);
  }
}

void DebugMap::selectEvent(int id) {
  if (id == m->selected) {
    return;
  }

  const auto it = std::ranges::find(m->events, id, &Event::id);
  if (id && it == m->events.end()) {
    return;
  }

  m->selected = id;
  m->table->clearRows();
  m->properties.clear();
  m->choose(-1);
  m->caption->setText(id ? glacier::trFormat("Event {}: {}", id, it->name) : "");
  setGeometry(geometry());
  selectionChanged.emit(id);
}

void DebugMap::setSelection(int id, const Json& details) {
  if (!id || id != m->selected || !details.is_object()) {
    return;
  }

  const int row = m->table->selectedRow();
  const auto previous = row >= 0 && row < static_cast<int>(m->properties.size()) ? m->properties[row].path : std::string{};
  const auto type = previous.empty() ? Json::value_t::null : m->properties[row].value.type();
  const int first = m->table->firstVisibleRow();
  m->syncing = true;
  m->table->clearRows();
  m->properties.clear();
  m->append(details, std::format("$gameMap._events[{}]", id), "", 0);
  const auto it = std::ranges::find(m->properties, previous, &Property::path);
  const int next = it == m->properties.end() ? -1 : static_cast<int>(it - m->properties.begin());
  m->table->setSelectedRow(next);
  m->table->scrollToRow(first);
  m->syncing = false;
  if (next < 0 || !m->editing || type != m->properties[next].value.type()) {
    m->choose(next);
  }
}

void DebugMap::setGeometry(const glacier::Rect& r) {
  glacier::Widget::setGeometry(r);
  m->form.setGeometry(r);
}

bool DebugMap::handleEvent(const glacier::render::InputEvent& e) {
  using enum glacier::render::InputEventType;
  if (!m->id || !isVisible() || !isEnabled()) {
    return false;
  }

  glacier::FocusChain focus(*this);
  if (m->table->handleScrollBarEvent(e)) {
    return true;
  }

  if (e.type == FocusLost || e.type == MouseLeave) {
    m->pressedEvent = m->panButton = 0;
    m->slider->setPressed(false);
    m->pointer = {-1, -1};
    m->info->setText(m->title);
    if (e.type == FocusLost && focus.current()) {
      focus.current()->setFocused(false);
    }

    return false;
  }

  if (e.type == KeyEscape && m->selected) {
    selectEvent(0);
    return true;
  }

  if (e.type == MouseWheel) {
    if (m->table->isVisible() && m->table->geometry().contains(m->pointer)) {
      return m->table->handleWheel(e.y, m->pointer);
    }

    if (!m->view.contains(m->pointer)) {
      return false;
    }

    if (e.control) {
      m->scale(m->tile * std::pow(1.25f, e.y), m->pointer);
    } else {
      m->follow->setChecked(false);
      m->scroll.x -= (e.x + (e.shift ? e.y : 0)) * 3 * m->tile;
      if (!e.shift) {
        m->scroll.y -= e.y * 3 * m->tile;
      }

      m->place();
    }

    return true;
  }

  if (e.type == MouseMove || e.type == MouseDown || e.type == MouseUp) {
    m->pointer = {e.x, e.y};
  }

  const auto p = m->pointer;
  if (e.type == MouseMove) {
    if (m->panButton) {
      m->scroll = m->scroll + (m->press - p);
      m->press = p;
      m->place();
      return true;
    }

    if (m->slider->isPressed()) {
      if (e.leftButtonHeld == false) {
        m->slider->setPressed(false);
      } else {
        m->slider->setValueFromPoint(p);
      }

      return true;
    }

    if (m->pressedEvent && (glacier::util::abs(p.x - m->press.x) > 3 || glacier::util::abs(p.y - m->press.y) > 3)) {
      m->pressedEvent = 0;
    }

    for (auto* item : focus.tabStops()) {
      item->setHovered(item->geometry().contains(p));
    }

    if (m->table->isVisible()) {
      m->table->handleMouseMove(p);
    }

    const int x = int(glacier::util::floor((p.x - m->origin.x) / m->tile));
    const int y = int(glacier::util::floor((p.y - m->origin.y) / m->tile));
    if (const auto* event = m->hit()) {
      m->info->setText(glacier::trFormat("Event {}: {}   ({}, {})   Page {}   {} {}", event->id, event->name, x, y, event->page + 1, event->image,
                                         event->running  ? glacier::tr("Running")
                                         : event->erased ? glacier::tr("Erased")
                                                         : ""));
    } else if (m->view.contains(p) && x >= 0 && y >= 0 && x < m->width && y < m->height) {
      const auto status = hasPassability() ? (m->tiles[y * m->width + x] == '.' ? glacier::tr("Passable") : glacier::tr("Blocked")) : "";
      m->info->setText(std::format("{}, {}   {}    {}", x, y, status, m->title));
    } else {
      m->info->setText(m->title);
    }

    return geometry().contains(p);
  }

  if (e.type == MouseDown) {
    if (e.button == 1) {
      focus.handleEvent(e);
    }

    if (m->view.contains(p)) {
      m->press = p;
      if (e.button == 2 || e.button == 3) {
        m->panButton = e.button;
        m->follow->setChecked(false);
      } else if (e.button == 1) {
        const auto* event = m->hit();
        m->pressedEvent = event ? event->id : 0;
      }

      return true;
    }

    auto* item = focus.current();
    if (e.button != 1 || !item || !item->geometry().contains(p)) {
      return false;
    }

    if (auto* button = dynamic_cast<glacier::AbstractButton*>(item)) {
      button->click();
    } else if (item == m->slider) {
      m->slider->setPressed(true);
      m->slider->setValueFromPoint(p);
    } else if (item == m->table) {
      m->table->handleClick(p);
    }

    return true;
  }

  if (e.type == MouseUp) {
    if (m->panButton && e.button == m->panButton) {
      m->panButton = 0;
      return true;
    }

    if (e.button == 1 && m->slider->isPressed()) {
      m->slider->setPressed(false);
      return true;
    }

    if (e.button == 1 && m->pressedEvent) {
      const int selected = std::exchange(m->pressedEvent, 0);
      if (const auto* event = m->hit(); event && event->id == selected) {
        selectEvent(selected);
      }

      return true;
    }

    return false;
  }

  if (focus.current() == m->edit) {
    std::string value(m->edit->text());
    if (e.type == TextInput) {
      value += e.text;
    } else if (e.type == KeyPaste) {
      value += glacier::ClipboardManager::instance().text().value_or("");
    } else if (e.type == KeyCopy || e.type == KeyCut) {
      if (!glacier::ClipboardManager::instance().setText(value) || e.type == KeyCopy) {
        return true;
      }

      value.clear();
    } else if (e.type == KeyDelete) {
      value.clear();
    } else if (e.type == KeyBackspace && !value.empty()) {
      auto i = value.size() - 1;
      while (i && (value[i] & 0xc0) == 0x80) {
        --i;
      }

      value.resize(i);
    } else if (e.type == KeyEnter) {
      m->apply->click();
      return true;
    } else {
      return focus.handleEvent(e);
    }

    m->edit->setText(std::move(value));
    return true;
  }

  if (e.control && (e.type == KeyUp || e.type == KeyDown || e.type == KeyHome)) {
    m->scale(e.type == KeyHome ? 0 : e.type == KeyUp ? m->tile * 1.25f : m->tile / 1.25f, glacier::util::rectCenter(m->view));
    return true;
  }

  return focus.handleEvent(e);
}

void DebugMap::paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m->id || m->view.width <= 0 || m->view.height <= 0) {
    return;
  }

  const auto& p = theme.palette;
  const auto view = m->view;
  const auto origin = m->origin;
  const float tile = m->tile;
  renderer.pushClipRect(view);
  renderer.drawRectFilled(view, p.windowBg);
  const int x0 = glacier::util::clamp(int(glacier::util::floor((view.x - origin.x) / tile)), 0, m->width);
  const int y0 = glacier::util::clamp(int(glacier::util::floor((view.y - origin.y) / tile)), 0, m->height);
  const int x1 = glacier::util::clamp(int(glacier::util::ceil((view.right() - origin.x) / tile)), 0, m->width);
  const int y1 = glacier::util::clamp(int(glacier::util::ceil((view.bottom() - origin.y) / tile)), 0, m->height);
  const glacier::Rect map{origin.x, origin.y, tile * m->width, tile * m->height};
  renderer.drawRectFilled(map, p.surfaceHover);
  if (hasPassability()) {
    // Collapse each run of blocked tiles into a single rectangle at fit zoom.
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1;) {
        if (m->tiles[y * m->width + x] != '#') {
          ++x;
          continue;
        }

        const int start = x++;
        while (x < x1 && m->tiles[y * m->width + x] == '#') {
          ++x;
        }

        renderer.drawRectFilled({origin.x + start * tile, origin.y + y * tile, (x - start) * tile, tile}, p.base);
      }
    }
  }

  if (tile >= 8) {
    for (int x = x0; x <= x1; ++x) {
      renderer.drawRectFilled({origin.x + x * tile, origin.y, 1, map.height}, p.border);
    }

    for (int y = y0; y <= y1; ++y) {
      renderer.drawRectFilled({origin.x, origin.y + y * tile, map.width, 1}, p.border);
    }
  }

  for (const auto& event : m->events) {
    const auto cell = tileRect(event.position.x, event.position.y);
    if (cell.right() < view.x || cell.bottom() < view.y || cell.x > view.right() || cell.y > view.bottom()) {
      continue;
    }

    const auto fill = event.running ? p.warning : event.erased || event.page < 0 ? p.textDisabled : event.image.empty() ? p.success : p.accent;
    const auto rect = glacier::util::rectInset(cell, glacier::Margins{tile * .12f, tile * .12f, tile * .12f, tile * .12f});
    renderer.drawRectFilled(rect, fill, tile * .15f);
    if (event.id == m->selected) {
      renderer.drawRectBorder(cell, p.textPrimary, glacier::util::max(1.5f, tile * .06f), tile * .18f);
    }

    if (tile >= 16) {
      const auto id = std::to_string(event.id);
      const auto size = renderer.measureText(id);
      if (size.width < rect.width && size.height < tile + 2) {
        renderer.drawText(glacier::util::centerTextInRect(cell, size), id,
                          glacier::util::colorContrastRatio(fill, p.textPrimary) > glacier::util::colorContrastRatio(fill, p.base) ? p.textPrimary : p.base);
      }
    }
  }

  const auto center = glacier::util::rectCenter(tileRect(m->player.x, m->player.y));
  const float radius = glacier::util::max(2.f, tile * .38f);
  const glacier::Vec2 dir = m->direction == 4 ? glacier::Vec2{-radius, 0} : m->direction == 6 ? glacier::Vec2{radius, 0} : m->direction == 8 ? glacier::Vec2{0, -radius} : glacier::Vec2{0, radius};
  const glacier::Vec2 side{-dir.y * .8f, dir.x * .8f};
  const glacier::Vec2 back = center - glacier::Vec2{dir.x * .6f, dir.y * .6f};
  const std::array<glacier::Vec2, 4> arrow{back + side, center + dir, back - side, back + side};
  renderer.drawStroke(arrow, p.base, glacier::util::max(3.f, tile * .16f));
  renderer.drawStroke(arrow, p.textPrimary, glacier::util::max(1.5f, tile * .09f));
  renderer.popClipRect();
}
} // namespace editor
