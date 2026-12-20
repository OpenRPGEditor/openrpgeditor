#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/ViewInput.hpp"

#include "glacier/core/String.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include <algorithm>
#include <cctype>
#include <format>

namespace editor {
using namespace glacier;
namespace {
constexpr int groupSize = 20;
int rangeStart(int id) { return id <= 0 ? id : ((id - 1) / groupSize) * groupSize + 1; }
bool matches(std::string_view name, std::string_view query) {
  return query.empty() || std::ranges::search(name, query, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }).begin() != name.end();
}
} // namespace
ObjectPicker::ObjectPicker()
: Dialog({}) {
  setOpen(false);
  m_search = emplaceChild<LineEdit>();
  m_groups = emplaceChild<TableView>();
  m_results = emplaceChild<TableView>();
  m_results->setFirstColumnWidth(74);
  m_groups->setObjectName("ranges");
  m_results->setObjectName("objects");
  m_search->textChanged.connect([this](std::string_view) {
    if (!m_rebuilding)
      filter();
  });
  m_groups->rowSelected.connect([this](int row) {
    if (!m_rebuilding && row >= 0)
      showGroup(row);
  });
  m_results->rowSelected.connect([this](int row) {
    if (row >= 0 && row < int(m_ids.size()))
      m_selected = m_ids[row];
    m_buttons[0]->setEnabled(row >= 0);
  });
  m_buttons[0] = emplaceChild<PushButton>();
  m_buttons[1] = emplaceChild<PushButton>();
  m_buttons[0]->clicked.connect([this] {
    if (m_results->selectedRow() >= 0)
      accept();
  });
  m_buttons[1]->clicked.connect([this] { reject(); });
}
void ObjectPicker::open(std::string title, Objects objects, int current, bool grouped) {
  setTitle(std::move(title));
  m_selected = current;
  m_initial = current;
  m_grouped = grouped;
  m_objects = std::move(objects);
  m_rebuilding = true;
  m_search->setText({});
  m_search->setPlaceholderText(tr("Search by ID or name"));
  m_groups->setHeaders({tr("Group")});
  m_results->setHeaders({tr("ID"), tr("Name")});
  m_buttons[0]->setText(tr("OK"));
  m_buttons[1]->setText(tr("Cancel"));
  m_rebuilding = false;
  filter();
  setOpen(true);
  for (auto* widget : FocusChain(*this).tabStops())
    widget->setFocused(widget == m_search);
}
int ObjectPicker::selectedId() const { return m_selected; }
void ObjectPicker::filter() {
  // Search spans the whole project, even while browsing a specific group.
  m_rebuilding = true;
  m_ranges.clear();
  m_groups->clearRows();
  const bool grouped = m_grouped && m_search->text().empty();
  m_groups->setVisible(grouped);
  int group = 0;
  if (grouped) {
    for (const auto& [id, name] : m_objects) {
      const int start = rangeStart(id);
      if (m_ranges.empty() || m_ranges.back() != start) {
        if (start == rangeStart(m_selected))
          group = int(m_ranges.size());
        m_ranges.push_back(start);
        const auto last = util::min<int64_t>(m_objects.rbegin()->first, int64_t(start) + groupSize - 1);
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
  int selection = 0;
  const auto query = m_search->text();
  for (const auto& [id, name] : m_objects) {
    if (m_groups->isVisible() && group < int(m_ranges.size()) && rangeStart(id) != m_ranges[group])
      continue;
    const auto number = std::format("{:04}", id);
    if (!matches(name, query) && !number.contains(query))
      continue;
    if (id == m_selected)
      selection = int(m_ids.size());
    m_ids.push_back(id);
    m_results->addRow({number, name});
  }
  m_buttons[0]->setEnabled(!m_ids.empty());
  if (!m_ids.empty())
    m_results->setSelectedRow(selection);
}
void ObjectPicker::step(int direction) {
  const int row = m_results->selectedRow() + direction;
  if (m_results->isRowEnabled(row))
    m_results->setSelectedRow(row);
  else if (m_groups->isVisible()) {
    const int group = m_groups->selectedRow() + direction;
    if (!m_groups->isRowEnabled(group))
      return;
    m_groups->setSelectedRow(group);
    if (direction < 0)
      m_results->setSelectedRow(m_results->rowCount() - 1);
  }
}
bool ObjectPicker::handle(const render::InputEvent& event) {
  if (!isOpen())
    return false;
  using enum render::InputEventType;
  const Vec2 point{event.x, event.y};
  FocusChain focus(*this);
  if (event.type == KeyEscape)
    reject();
  else if (handleMove(event, m_viewport) || handleViewScrollBars(event, {m_groups, m_results}))
    return true;
  else if (event.type == KeyEnter) {
    if (m_buttons[1]->isFocused())
      reject();
    else if (m_buttons[0]->isEnabled())
      accept();
  } else if (event.type == TextInput || event.type == KeyBackspace) {
    std::string text(m_search->text());
    if (event.type == TextInput)
      text += event.text;
    else if (!text.empty()) {
      size_t pos = text.size() - 1;
      while (pos && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80)
        --pos;
      text.resize(pos);
    }
    m_search->setText(std::move(text));
  } else if (event.type == KeyDown || event.type == KeyUp) {
    if (m_groups->isFocused() && m_groups->isVisible())
      focus.handleEvent(event);
    else
      step(event.type == KeyDown ? 1 : -1);
  } else if (event.type == MouseMove) {
    m_pointer = point;
    m_groups->handleMouseMove(point);
    m_results->handleMouseMove(point);
    for (auto* button : m_buttons)
      if (button)
        button->setHovered(button->geometry().contains(point));
  } else if (event.type == MouseWheel) {
    m_groups->handleWheel(event.y, m_pointer);
    m_results->handleWheel(event.y, m_pointer);
  } else if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    m_groups->handleClick(point);
    if (m_results->handleClick(point) && event.clicks >= 2)
      accept();
    for (auto* button : m_buttons)
      if (button && button->isEnabled() && button->geometry().contains(point))
        button->click();
  } else
    focus.handleEvent(event);
  return true;
}
void ObjectPicker::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  const auto& metrics = renderer.window().displayMetrics();
  m_viewport = {0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(m_viewport, {540, 610});
  const auto area = contentsRect().inset(Margins::uniform(12));
  m_search->setGeometry({area.x, area.y, area.width, 30});
  const float side = m_groups->isVisible() ? util::min(145.f, area.width * .36f) : 0.f;
  const float offset = side > 0 ? side + 8 : 0;
  const float height = util::max(1.f, area.height - 80);
  m_groups->setGeometry({area.x, area.y + 38, side, height});
  m_results->setGeometry({area.x + offset, area.y + 38, area.width - offset, height});
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, m_buttons);
  renderer.drawRectFilled(m_viewport, Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_selected != m_initial);
  Dialog::render(renderer, theme);
}
} // namespace editor
