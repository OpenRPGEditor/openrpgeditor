#include "Editor/Map/Commands/CommandPicker.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>

namespace editor {
using namespace glacier;
namespace {
struct Tab {
  const char* label;
  std::vector<std::vector<int>> columns;
};
// Keep related commands in the same columns as the original command window.
const Tab tabs[]{{trNoop("Actor"), {{311, 312, 326, 315, 316, 318}, {125, 313, 319, 320, 321, 314}, {126, 127, 128, 129, 324, 325, 317}, {334, 335, 336, 331, 332, 342, 333}}},
                 {trNoop("Audio"), {{241, 243, 242, 244}, {245, 246, 261}, {249, 250, 251}}},
                 {trNoop("Flow Control"), {{108, 111, 112, 118, 119, 113, 230}, {121, 123, 122, 117, 124, 214, 115}, {201, 203, 202, 355, 356, 357, 353, 354}}},
                 {trNoop("Scene"), {{101, 102, 105, 103, 104, 205}, {212, 337, 213, 302, 301, 303}, {211, 206, 340, 217}}},
                 {trNoop("Screen"), {{231, 232, 233, 234, 235}, {223, 224, 225, 221, 222}, {236, 204}}},
                 {trNoop("System"), {{351, 352, 135, 134, 137, 136}, {132, 140, 133, 139, 281, 284}, {322, 282, 283, 323, 216, 138}}}};
} // namespace

CommandPicker::CommandPicker(Caption caption)
: Dialog(tr("Command Window"))
, m_caption(caption) {
  setOpen(false);
  m_tabs = emplaceChild<TabWidget>();
  m_tabs->setObjectName("commandTabs");
  m_tabs->setScrollButtonsVisible(true);
  for (size_t tab = 0; tab < std::size(tabs); ++tab) {
    m_tabs->addTab(tr(tabs[tab].label));
    int x = 0;
    for (const auto& column : tabs[tab].columns) {
      int y = 0;
      for (int code : column) {
        auto* button = emplaceChild<PushButton>();
        button->setObjectName("command" + std::to_string(code));
        button->setIcon(ResourceManager::instance()->loadEditorTexture(commandIconPath(code)));
        button->setIconSize({18, 18});
        button->setTextAlignment(Alignment::Leading);
        button->clicked.connect([this, code, button] {
          if (button->isVisible() && isOpen()) {
            m_selection = code;
            accept();
          }
        });
        m_entries.push_back({code, int(tab), x, y, button});
        if (code != 356)
          ++y;
      }
      ++x;
    }
  }
  m_tabs->currentChanged.connect([this](int index) { showTab(index); });
  m_cancel = emplaceChild<PushButton>();
  m_cancel->clicked.connect([this] { reject(); });
  translate();
  m_translation = translations().changed.connectScoped([this] { translate(); });
}

void CommandPicker::translate() {
  setTitle(tr("Command Window"));
  m_cancel->setText(tr("Cancel"));
  for (size_t i = 0; i < std::size(tabs); ++i)
    m_tabs->setTabText(int(i), tr(tabs[i].label));
  for (const auto& entry : m_entries)
    entry.button->setText(m_caption(entry.code));
}

void CommandPicker::focus(Widget* widget) {
  m_tabs->setFocused(widget == m_tabs);
  m_cancel->setFocused(widget == m_cancel);
  for (const auto& entry : m_entries)
    entry.button->setFocused(widget == entry.button);
}

void CommandPicker::showTab(int index) {
  for (const auto& entry : m_entries) {
    entry.button->setVisible(entry.tab == index && entry.code != (m_mz ? 356 : 357));
    entry.button->setHovered(false);
    entry.button->setPressed(false);
  }
  m_pressed = nullptr;
  focus(m_tabs);
}

void CommandPicker::open(bool mz, int current) {
  m_mz = mz;
  m_selection = 0;
  setOpen(true);
  const auto it = std::ranges::find(m_entries, current, &Entry::code);
  if (it != m_entries.end())
    m_tabs->setCurrentIndex(it->tab);
  showTab(m_tabs->currentIndex());
  if (it != m_entries.end() && it->button->isVisible())
    focus(it->button);
}

void CommandPicker::navigate(int dx, int dy) {
  const auto it = std::ranges::find_if(m_entries, [](const Entry& entry) { return entry.button->isFocused(); });
  if (it == m_entries.end())
    return;
  if (it->row + dy < 0) {
    focus(m_tabs);
    return;
  }
  const Entry* best = nullptr;
  for (const auto& entry : m_entries) {
    if (!entry.button->isVisible() || entry.column != it->column + dx)
      continue;
    if (!best || std::abs(entry.row - it->row - dy) < std::abs(best->row - it->row - dy))
      best = &entry;
  }
  if (best)
    focus(best->button);
}

void CommandPicker::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen())
    return;
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (handleMove(event, viewport))
    return;
  if (event.type == FocusLost || (event.type == MouseMove && event.leftButtonHeld == false)) {
    if (auto* button = std::exchange(m_pressed, nullptr))
      button->setPressed(false);
  }
  if (event.type == KeyTab && event.control) {
    m_tabs->setCurrentIndex((m_tabs->currentIndex() + m_tabs->count() + (event.shift ? -1 : 1)) % m_tabs->count());
    return;
  }
  if (m_tabs->isFocused() && (event.type == KeyDown || event.type == KeyEnter || event.type == KeySpace)) {
    for (const auto& entry : m_entries)
      if (entry.button->isVisible()) {
        focus(entry.button);
        break;
      }
    return;
  }
  FocusChain chain(*this);
  if (dynamic_cast<PushButton*>(chain.current()) && (event.type == KeyLeft || event.type == KeyRight || event.type == KeyUp || event.type == KeyDown)) {
    navigate((event.type == KeyRight) - (event.type == KeyLeft), (event.type == KeyDown) - (event.type == KeyUp));
    return;
  }
  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove)
    for (auto* item : chain.tabStops())
      item->setHovered(item->geometry().contains(point));
  if (event.type == MouseDown && event.button == 1) {
    chain.handleEvent(event);
    if (auto* button = dynamic_cast<PushButton*>(chain.current())) {
      m_pressed = button;
      button->setPressed(true);
      return;
    }
  }
  if (event.type == MouseUp && event.button == 1 && m_pressed) {
    auto* button = std::exchange(m_pressed, nullptr);
    button->setPressed(false);
    if (button->geometry().contains(point))
      button->click();
    return;
  }
  if (m_tabs->handleEvent(event))
    return;
  if (event.type != MouseDown)
    chain.handleEvent(event);
}

void CommandPicker::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  const auto& metrics = renderer.window().displayMetrics();
  // Keep the window stationary as translated captions and column counts vary between tabs.
  float desiredWidth = 790.f;
  for (const auto& item : m_entries)
    desiredWidth = util::max(desiredWidth, item.button->sizeHint().width * tabs[item.tab].columns.size() + 76.f);
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport, {desiredWidth, 456});
  const auto area = contentsRect().inset(Margins::uniform(12));
  m_tabs->setGeometry({area.x, area.y, area.width, area.height - 46});
  const float top = area.y + TabWidget::kTabBarHeight + 12;
  const int columns = int(tabs[m_tabs->currentIndex()].columns.size());
  const float dx = (area.width - 16) / columns;
  const float dy = (area.bottom() - top - 50) / 7;
  for (const auto& item : m_entries)
    if (item.button->isVisible())
      item.button->setGeometry({area.x + 12 + item.column * dx, top + item.row * dy, util::max(1.f, dx - 8), util::max(1.f, dy - 7)});
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, {nullptr, m_cancel, nullptr});
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
}
} // namespace editor
