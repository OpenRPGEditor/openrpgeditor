#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/ViewInput.hpp"
#include <string>
#include <system_error>

#if ORE_COMPILE_LAYOUTS
#include "Editor/Picker/ObjectPicker.ui.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/String.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <utility>

namespace editor {
namespace {
constexpr int GROUP_SIZE = 20;

enum class ObjectColumn : std::uint8_t {
  Id,
  Name,
};

int rangeStart(int id) {
  return id <= 0 ? id : ((id - 1) / GROUP_SIZE) * GROUP_SIZE + 1;
}

bool matches(std::string_view name, std::string_view query) {
  return query.empty() || std::ranges::search(name, query, [](unsigned char a, unsigned char b) {
                            return std::tolower(a) == std::tolower(b);
                          }).begin() != name.end();
}
} // namespace

bool ObjectPicker::loadForm() {
  m_form = emplaceChild<glacier::JsonLayout>();
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::OBJECT_PICKER, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/ObjectPicker.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  if (!loaded) {
    diagnostics.error("{}", glacier::tr("Could not load the object picker form"));
    return false;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "ObjectPicker");
#endif
  bool valid = true;
  const auto bind = [&]<typename T>(T*& control, const std::string& id) {
    control = dynamic_cast<T*>(m_form->widget(id));
    if (!control) {
      diagnostics.error("{}", glacier::trFormat("Missing object picker control {}", id));
      valid = false;
    }
  };

  bind(m_search, "search");
  bind(m_clear, "clearSearch");
  bind(m_groupObjects, "groupObjects");
  bind(m_groups, "ranges");
  bind(m_results, "objects");
  bind(m_editing, "editing");
  bind(m_nameLabel, "nameLabel");
  bind(m_name, "objectName");
  bind(m_changeMaximum, "changeMaximum");
  bind(m_maximum, "maximum");
  bind(m_coordinates, "coordinates");
  bind(m_x, "positionX");
  bind(m_y, "positionY");
  bind(m_message, "message");
  bind(m_buttonRow, "footer");
  bind(m_buttons[0], "ok");
  bind(m_buttons[1], "cancel");
  bind(m_buttons[2], "apply");
  return valid;
}

ObjectPicker::ObjectPicker()
: glacier::Dialog({}) {
  setOpen(false);
  m_ready = loadForm();
  if (!m_ready) {
    return;
  }

  m_results->setFirstColumnWidth(74);
  m_results->setSortingEnabled(true);
  m_results->sortRequested.connect([this](int, glacier::TableView::SortOrder) {
    showGroup(m_groups->selectedRow());
  });

  m_groupObjects->setCheckable(true);
  m_groupObjects->clicked.connect([this] {
    filter();
  });

  m_clear->clicked.connect([this] {
    m_search->setText({});
    focus(m_search);
  });

  m_search->textChanged.connect([this](std::string_view) {
    if (!m_rebuilding) {
      filter();
    }
  });

  m_groups->rowSelected.connect([this](int row) {
    if (!m_rebuilding && row >= 0) {
      showGroup(row);
    }
  });

  m_results->rowSelected.connect([this](int row) {
    select(row);
  });

  m_name->textChanged.connect([this](std::string_view text) {
    if (m_rebuilding || !m_commit || m_results->selectedRow() < 0) {
      return;
    }

    m_objects.at(m_selected) = text;
    m_results->setCellText(m_results->selectedRow(), magic_enum::enum_integer(ObjectColumn::Name), std::string(text));
    modified();
  });

  m_changeMaximum->clicked.connect([this] {
    if (m_editingMaximum) {
      resizeCatalogue();
    } else {
      editMaximum(true);
    }
  });

  m_maximum->textChanged.connect([this](std::string_view) {
    if (m_limit && !m_pending) {
      m_confirm.reset();
      m_message->setText(glacier::tr("Reducing the maximum removes records above the new limit."));
    }
  });

  m_buttons[0]->clicked.connect([this] {
    if (m_limit) {
      resizeCatalogue();
    } else {
      commit(true);
    }
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  m_buttons[2]->clicked.connect([this] {
    commit(false);
  });

  m_translation = glacier::translations().changed.connectScoped([this] {
    translate();
  });

  finished.connect([this](glacier::DialogCode) {
    m_commit = {};
    m_check = {};
    m_position = {};
    m_pending.reset();
  });
}

void ObjectPicker::open(std::string title, Objects objects, int current, bool grouped, Commit commit, int nameLimit) {
  if (!m_ready) {
    return;
  }

  setTitle(std::move(title));
  m_minimum = 1;
  m_ceiling = std::max(nameLimit, static_cast<int>(objects.size()));
  m_limit.reset();
  m_confirm.reset();
  m_pending.reset();
  m_check = {};
  m_position = {};
  m_x->setFocused(false);
  m_y->setFocused(false);
  m_coordinates->setVisible(false);
  m_changeMaximum->setVisible(true);
  m_maximum->setEnabled(true);
  m_selected = m_initial = current;
  m_groupObjects->setChecked(grouped);
  m_objects = std::move(objects);
  m_commit = std::move(commit);
  if (m_commit && !m_objects.empty() && (m_objects.begin()->first != 1 || m_objects.rbegin()->first != int(m_objects.size()))) {
    m_commit = {};
  }

  m_original = m_commit ? m_objects : Objects{};
  m_editing->setVisible(bool(m_commit));
  m_buttons[2]->setVisible(bool(m_commit));
  if (auto* button = std::exchange(m_pressed, nullptr)) {
    button->setPressed(false);
  }

  m_rebuilding = true;
  m_search->setText({});
  m_rebuilding = false;
  editMaximum(false);
  m_results->setSortIndicator(magic_enum::enum_integer(ObjectColumn::Id), glacier::TableView::SortOrder::Ascending);
  filter();
  setOpen(true);
  focus(m_search);
}

void ObjectPicker::openPosition(std::string title, Objects maps, Position start, bool grouped, CommitPosition commit) {
  if (!m_ready || !commit || !maps.contains(start.mapId)) {
    return;
  }

  open(std::move(title), std::move(maps), start.mapId, grouped);
  m_start = start;
  m_position = std::move(commit);
  m_x->setText(std::to_string(start.x));
  m_y->setText(std::to_string(start.y));
  m_coordinates->setVisible(true);
  showCoordinates(start.mapId > 0);
}

void ObjectPicker::showCoordinates(bool enabled) {
  if (!enabled) {
    m_x->setFocused(false);
    m_y->setFocused(false);
  }

  m_x->setEnabled(enabled);
  m_y->setEnabled(enabled);
  m_message->setVisible(false);
}

bool ObjectPicker::commitPosition() {
  Position target{.mapId = m_selected};
  if (m_selected > 0) {
    const auto read = [this](glacier::LineEdit* field, int& value) {
      const auto text = field->text();
      const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
      if (result.ec == std::errc{} && result.ptr == text.data() + text.size() && value >= 0 && !text.starts_with('-')) {
        return true;
      }

      m_message->setText(glacier::tr("Enter a non-negative whole number for each coordinate."));
      m_message->setVisible(true);
      focus(field);
      return false;
    };

    if (!read(m_x, target.x) || !read(m_y, target.y)) {
      return false;
    }
  }

  const auto error = m_position(target);
  if (!error.empty()) {
    m_message->setText(error);
    m_message->setVisible(true);
    return false;
  }

  return true;
}

glacier::LineEdit* ObjectPicker::focusedCoordinate() const {
  if (m_position) {
    for (auto* field : {m_x, m_y}) {
      if (field->isEnabled() && field->isFocused()) {
        return field;
      }
    }
  }

  return nullptr;
}

void ObjectPicker::openMaximum(std::string title, Objects objects, int current, bool grouped, int maximum, CheckMaximum check, int minimum, int ceiling) {
  if (!m_ready || minimum < 0 || ceiling < minimum || maximum < 0 || maximum > ceiling) {
    return;
  }

  open(std::move(title), std::move(objects), current, grouped);
  m_minimum = minimum;
  m_ceiling = ceiling;
  m_limit = maximum;
  m_check = std::move(check);
  m_editing->setVisible(true);
  m_changeMaximum->setVisible(false);
  editMaximum(true);
}

void ObjectPicker::translate() {
  m_search->setPlaceholderText(glacier::tr("Search by ID or name"));
  m_groups->setHeaders({glacier::tr("Group")});
  m_results->setHeaders({glacier::tr("ID"), glacier::tr("Name")});
  m_buttons[0]->setText(m_limit ? glacier::tr("Set Maximum") : glacier::tr("OK"));
  m_buttons[1]->setText(glacier::tr("Cancel"));
  m_buttons[2]->setText(glacier::tr("Apply"));
  m_clear->setText(glacier::tr("Clear"));
  m_groupObjects->setText(glacier::trFormat("Groups of {}", GROUP_SIZE));
  m_nameLabel->setText(m_editingMaximum ? glacier::tr("Maximum") : glacier::tr("Name"));
  m_changeMaximum->setText(m_editingMaximum ? glacier::tr("Set Maximum") : glacier::tr("Change Maximum…"));
}

void ObjectPicker::focus(glacier::Widget* widget) {
  for (auto* stop : glacier::FocusChain(*this).tabStops()) {
    stop->setFocused(stop == widget);
  }

  m_replaceText = widget == m_name || widget == m_maximum;
  if (auto* coordinate = focusedCoordinate(); coordinate != nullptr) {
    coordinate->selectAll();
  }
}

void ObjectPicker::select(int row) {
  const bool valid = row >= 0 && row < int(m_ids.size());
  if (valid) {
    m_selected = m_ids[row];
  }

  m_buttons[0]->setEnabled(m_limit ? !m_pending : valid && !m_editingMaximum);
  if (m_position) {
    showCoordinates(valid && m_selected > 0);
  }

  m_name->setEnabled(valid);
  if (m_commit) {
    m_rebuilding = true;
    m_name->setText(valid ? m_objects.at(m_selected) : std::string{});
    m_rebuilding = false;
    m_replaceText = true;
  }
}

void ObjectPicker::modified() {
  m_dirty = m_commit && m_original != m_objects;
  m_buttons[2]->setEnabled(m_dirty && !m_editingMaximum);
  m_message->setVisible(false);
}

void ObjectPicker::editMaximum(bool editing) {
  m_editingMaximum = editing;
  m_name->setVisible(!editing);
  m_maximum->setVisible(editing);
  m_buttons[0]->setEnabled(m_limit || (!editing && m_results->selectedRow() >= 0));
  modified();
  translate();
  if (editing) {
    m_maximum->setText(std::to_string(m_limit.value_or(static_cast<int>(m_objects.size()))));
    m_message->setText(m_limit ? glacier::tr("Reducing the maximum removes records above the new limit.") : glacier::tr("Reducing the maximum removes names above the new limit."));
    m_message->setVisible(true);
    focus(m_maximum);
  } else {
    focus(m_results);
  }
}

void ObjectPicker::checkMaximum() {
  if (!m_pending) {
    return;
  }

  const int limit = *m_pending;
  const auto error = m_check ? m_check(limit) : std::optional<std::string>{std::string{}};
  if (!error) {
    m_message->setText(glacier::tr("Checking references…"));
    m_maximum->setEnabled(false);
    m_buttons[0]->setEnabled(false);
    return;
  }

  m_pending.reset();
  if (error->empty()) {
    m_limit = limit;
    accept();
    return;
  }

  m_message->setText(*error);
  m_maximum->setEnabled(true);
  m_buttons[0]->setEnabled(true);
  m_confirm.reset();
  focus(m_maximum);
}

void ObjectPicker::resizeCatalogue() {
  if (m_pending) {
    return;
  }

  const auto text = m_maximum->text();
  int limit{};
  auto result = std::from_chars(text.data(), text.data() + text.size(), limit);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || limit < m_minimum || limit > m_ceiling) {
    m_message->setText(glacier::trFormat("Enter a maximum from {} to {}.", m_minimum, m_ceiling));
    m_message->setVisible(true);
    focus(m_maximum);
    return;
  }

  if (m_limit) {
    if (limit < *m_limit && m_confirm != limit) {
      m_confirm = limit;
      m_message->setText(glacier::trFormat("Remove records above {}? Press Set Maximum again to confirm.", limit));
      focus(m_maximum);
      return;
    }

    m_pending = limit;
    checkMaximum();
    return;
  }

  m_objects.erase(m_objects.upper_bound(limit), m_objects.end());
  while (int(m_objects.size()) < limit) {
    m_objects.try_emplace(int(m_objects.size()) + 1);
  }

  m_selected = glacier::util::clamp(m_selected, 1, limit);
  editMaximum(false);
  m_search->setText({});
  filter();
  focus(m_results);
}

void ObjectPicker::commit(bool close) {
  if (m_editingMaximum || (close && m_results->selectedRow() < 0)) {
    return;
  }

  if (m_position && !commitPosition()) {
    return;
  }

  if (m_dirty) {
    if (!m_commit(m_original, m_objects)) {
      m_message->setText(glacier::tr("Could not update names. Reopen the picker and try again."));
      m_message->setVisible(true);
      return;
    }

    m_original = m_objects;
    modified();
  }

  if (close) {
    accept();
  }
}

int ObjectPicker::selectedId() const {
  return m_selected;
}

void ObjectPicker::filter() {
  // Search spans the whole project, even while browsing a specific group.
  m_rebuilding = true;
  m_ranges.clear();
  m_groups->clearRows();
  const bool searching = !m_search->text().empty();
  m_groupObjects->setEnabled(!searching);
  m_groupObjects->setToolTip(searching ? glacier::tr("Clear the search to switch views.") : glacier::tr("Switch between a flat list and groups of IDs."));
  const bool grouped = m_groupObjects->isChecked() && !searching;
  m_groups->setVisible(grouped);
  int group = 0;
  if (grouped) {
    for (const auto& [id, name] : m_objects) {
      const int start = rangeStart(id);
      if (m_ranges.empty() || m_ranges.back() != start) {
        if (start == rangeStart(m_selected)) {
          group = int(m_ranges.size());
        }

        m_ranges.push_back(start);
        const auto last = glacier::util::min<int64_t>(m_objects.rbegin()->first, int64_t(start) + GROUP_SIZE - 1);
        m_groups->addRow({start <= 0 ? name : std::format("{:04} – {:04}", start, last)});
      }
    }

    m_groups->setSelectedRow(group);
  }

  m_rebuilding = false;
  showGroup(group);
}

void ObjectPicker::showGroup(int group) {
  m_results->clearRows();
  m_ids.clear();
  const auto query = m_search->text();
  const bool grouped = m_groups->isVisible() && group >= 0 && std::cmp_less(group, m_ranges.size());
  for (const auto& [id, name] : m_objects) {
    if (grouped && rangeStart(id) != m_ranges.at(group)) {
      continue;
    }

    if (matches(name, query) || std::format("{:04}", id).contains(query)) {
      m_ids.push_back(id);
    }
  }

  const bool descending = m_results->sortOrder() == glacier::TableView::SortOrder::Descending;
  if (m_results->sortColumn() == magic_enum::enum_integer(ObjectColumn::Name)) {
    std::ranges::stable_sort(m_ids, [this, descending](int left, int right) {
      const int order = m_objects.at(left).compare(m_objects.at(right));
      return descending ? order > 0 : order < 0;
    });
  } else if (descending) {
    std::ranges::reverse(m_ids);
  }

  int selection = 0;
  for (const int id : m_ids) {
    if (id == m_selected) {
      selection = m_results->rowCount();
    }

    m_results->addRow({std::format("{:04}", id), m_objects.at(id)});
  }

  if (!m_ids.empty()) {
    m_results->setSelectedRow(selection);
  } else {
    select(-1);
  }
}

void ObjectPicker::step(int direction) {
  const int row = m_results->selectedRow() + direction;
  if (m_results->isRowEnabled(row)) {
    m_results->setSelectedRow(row);
  } else if (m_groups->isVisible()) {
    const int group = m_groups->selectedRow() + direction;
    if (!m_groups->isRowEnabled(group)) {
      return;
    }

    m_groups->setSelectedRow(group);
    if (direction < 0) {
      m_results->setSelectedRow(m_results->rowCount() - 1);
    }
  }
}

bool ObjectPicker::handle(const glacier::render::InputEvent& event) {
  if (!isOpen()) {
    return false;
  }

  using enum glacier::render::InputEventType;
  const glacier::Vec2 point{event.x, event.y};
  glacier::FocusChain focus(*this);
  const bool lost = (event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false;
  if (m_pressed != nullptr && (lost || event.type == KeyEscape || event.type == MouseDown || event.type == FocusLost)) {
    m_pressed->setPressed(false);
    m_pressed = nullptr;
  }

  if (event.type == KeyEscape) {
    if (m_editingMaximum && !m_limit) {
      editMaximum(false);
    } else {
      reject();
    }
  } else if (handleMove(event, m_viewport) || handleViewScrollBars(event, {m_groups, m_results})) {
    return true;
  } else if (event.type == KeyEnter) {
    if (auto* button = dynamic_cast<glacier::PushButton*>(focus.current())) {
      button->click();
    } else if (m_editingMaximum) {
      resizeCatalogue();
    } else if (m_groups->isFocused() && m_groups->isVisible()) {
      this->focus(m_results);
    } else {
      commit(true);
    }
  } else if (auto* coordinate = focusedCoordinate(); coordinate != nullptr && (event.type == KeyUp || event.type == KeyDown || (event.type != MouseDown && coordinate->handleEvent(event)))) {
    return true;
  } else if (event.type == TextInput || event.type == KeyBackspace || event.type == KeyDelete) {
    if (m_pending) {
      return true;
    }

    auto* field = m_search;
    if (m_editingMaximum && (!m_limit || !m_search->isFocused())) {
      field = m_maximum;
    } else if (m_commit && m_name->isFocused() && m_name->isEnabled()) {
      field = m_name;
    }

    if (!field->isFocused()) {
      this->focus(field);
    }

    std::string text(field->text());
    if ((field != m_search && m_replaceText) || event.type == KeyDelete) {
      text.clear();
    }

    m_replaceText = false;
    if (event.type == TextInput) {
      text += event.text;
    } else if (!text.empty()) {
      auto pos = text.size() - 1;
      while (pos && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80) {
        --pos;
      }

      text.resize(pos);
    }

    field->setText(std::move(text));
  } else if (event.type == KeyDown || event.type == KeyUp) {
    if (m_groups->isFocused() && m_groups->isVisible()) {
      focus.handleEvent(event);
    } else if (!m_editingMaximum) {
      step(event.type == KeyDown ? 1 : -1);
    }
  } else if (event.type == KeyInput && m_search->isFocused() && (event.matches(glacier::Key::PageDown) || event.matches(glacier::Key::PageUp))) {
    if (!m_editingMaximum && m_results->rowCount() > 0) {
      const int page = m_results->visibleRowCount();
      const int offset = event.key == glacier::Key::PageDown ? page : -page;
      m_results->setSelectedRow(glacier::util::clamp(m_results->selectedRow() + offset, 0, m_results->rowCount() - 1));
    }
  } else if (event.type == KeyHome || event.type == KeyEnd) {
    auto* list = m_groups->isFocused() && m_groups->isVisible() ? m_groups : m_results;
    if (list->rowCount()) {
      list->setSelectedRow(event.type == KeyHome ? 0 : list->rowCount() - 1);
    }
  } else if (event.type == KeyLeft && m_groups->isVisible() && m_results->isFocused()) {
    this->focus(m_groups);
  } else if (event.type == KeyRight && m_groups->isVisible() && m_groups->isFocused()) {
    this->focus(m_results);
  } else if (event.type == MouseMove) {
    m_pointer = point;
    m_groups->handleMouseMove(point);
    m_results->handleMouseMove(point);
    for (auto* widget : focus.tabStops()) {
      widget->setHovered(widget->geometry().contains(point));
    }

    if (m_pressed) {
      m_pressed->setPressed(m_pressed->geometry().contains(point));
    }
  } else if (event.type == MouseWheel) {
    if (m_groups->isVisible()) {
      m_groups->handleWheel(event.y, m_pointer);
    }

    m_results->handleWheel(event.y, m_pointer);
  } else if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    m_replaceText = m_maximum->isFocused() || m_name->isFocused();
    if (auto* coordinate = focusedCoordinate(); coordinate != nullptr) {
      coordinate->selectAll();
    }

    if (m_groups->isVisible() && m_groups->handleClick(point)) {
      return true;
    }

    if (m_results->handleClick(point)) {
      if (event.clicks >= 2 && m_position && m_selected > 0) {
        this->focus(m_x);
      } else if (event.clicks >= 2) {
        commit(true);
      }
    } else if (auto* button = dynamic_cast<glacier::PushButton*>(focus.current()); button && button->geometry().contains(point)) {
      m_pressed = button;
      button->setPressed(true);
    }
  } else if (event.type == MouseUp && event.button == 1) {
    if (auto* button = std::exchange(m_pressed, nullptr)) {
      button->setPressed(false);
      if (button->isFocused() && button->isVisible() && button->isEnabled() && button->geometry().contains(point)) {
        button->click();
      }
    }
  } else {
    focus.handleEvent(event);
    if (event.type == KeyTab) {
      m_replaceText = m_maximum->isFocused() || m_name->isFocused();
      if (auto* coordinate = focusedCoordinate(); coordinate != nullptr) {
        coordinate->selectAll();
      }
    }
  }

  return true;
}

void ObjectPicker::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_pending) {
    checkMaximum();
    if (!isOpen()) {
      return;
    }
  }

  m_viewport = renderer.currentClipRect();
  layoutIn(m_viewport, {.width = 540, .height = (m_commit || m_limit || m_position) ? 652.F : 610.F});
  const auto area = contentsRect().inset(glacier::Margins::uniform(12));
  m_form->setGeometry(area);
  m_footer.layout(m_buttonRow->geometry(), m_buttons);
  renderer.drawRectFilled(m_viewport, glacier::Color::fromHex(0, .3f));
  const bool moved = m_position && m_selected > 0 && (m_x->text() != std::to_string(m_start.x) || m_y->text() != std::to_string(m_start.y));
  setModifiedTitle(*this, m_limit ? m_maximum->text() != std::to_string(*m_limit) : moved || m_dirty || m_selected != m_initial);
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
