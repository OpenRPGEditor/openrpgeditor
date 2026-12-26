#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandPicker.hpp"
#include "Editor/Map/Commands/CommandPresets.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#if ORE_COMPILE_LAYOUTS
#include "Editor/Map/Commands/CommandPicker.ui.hpp"
#endif
#include <algorithm>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
struct Tab {
  const char* label;
  std::vector<std::vector<int>> columns;
};

// Keep related commands in the same columns as the original command window.
const Tab TABS[]{{trNoop("Actor"), {{311, 312, 326, 315, 316, 318}, {125, 313, 319, 320, 321, 314}, {126, 127, 128, 129, 324, 325, 317}, {334, 335, 336, 331, 332, 342, 333}}},
                 {trNoop("Audio"), {{241, 243, 242, 244}, {245, 246, 261}, {249, 250, 251}}},
                 {trNoop("Flow Control"), {{108, 111, 112, 118, 119, 113, 230}, {121, 123, 122, 117, 124, 214, 115}, {201, 203, 202, 355, 356, 357, 353, 354}}},
                 {trNoop("Scene"), {{101, 102, 105, 103, 104, 205}, {212, 337, 213, 302, 301, 303}, {211, 206, 340, 217}}},
                 {trNoop("Screen"), {{231, 232, 233, 234, 235}, {223, 224, 225, 221, 222}, {236, 204}}},
                 {trNoop("System"), {{351, 352, 135, 134, 137, 136}, {132, 140, 133, 139, 281, 284}, {322, 282, 283, 323, 216, 138}}}};
} // namespace

CommandPicker::CommandPicker(Caption caption)
: glacier::Dialog(glacier::tr("Command Window"))
, m_caption(caption) {
  setOpen(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::COMMAND_PICKER, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/CommandPicker.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  m_preset = dynamic_cast<glacier::ComboBox*>(m_form->widget("commandPreset"));
  m_tabs = dynamic_cast<glacier::TabWidget*>(m_form->widget("commandTabs"));
  m_buttonRow = m_form->widget("footer");
  m_cancel = dynamic_cast<glacier::PushButton*>(m_form->widget("cancel"));
  if (!loaded || !m_preset || !m_tabs || !m_buttonRow || !m_cancel) {
    diagnostics.error("{}", glacier::tr("Could not load the command picker form"));
    return;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "CommandPicker");
#endif
  m_tabs->setScrollButtonsVisible(true);
  for (size_t tab = 0; tab < std::size(TABS); ++tab) {
    auto* page = m_tabs->emplaceChild<glacier::Widget>();
    auto* columns = page->setLayout<glacier::HBoxLayout>();
    columns->setMargins(glacier::Margins::uniform(6));
    columns->setSpacing(8);
    m_tabs->addTab(page, glacier::tr(TABS[tab].label));
    int x = 0;
    for (const auto& column : TABS[tab].columns) {
      auto* group = page->emplaceChild<glacier::Widget>();
      group->setSizePolicy(glacier::SizePolicy::Ignored, glacier::SizePolicy::Expanding);
      columns->addWidget(group, 1);
      auto* rows = group->setLayout<glacier::VBoxLayout>();
      rows->setMargins({});
      rows->setSpacing(7);
      int y = 0;
      for (int code : column) {
        auto* button = group->emplaceChild<glacier::PushButton>();
        button->setSizePolicy(glacier::SizePolicy::Ignored, glacier::SizePolicy::Ignored);
        rows->addWidget(button, 1);
        button->setObjectName("command" + std::to_string(code));
        button->setIcon(ResourceManager::instance()->loadEditorTexture(commandIconPath(code)));
        button->setIconSize({18, 18});
        button->setTextAlignment(glacier::Alignment::Leading);
        button->clicked.connect([this, code, button] {
          if (button->isVisible() && isOpen()) {
            m_selection = code;
            accept();
          }
        });

        m_entries.push_back({code, int(tab), x, y, button});
        if (code != 356) {
          ++y;
        }
      }

      // The MV and MZ plugin commands share one slot. Reserve seven
      // rows on every page so shorter columns keep their alignment.
      for (; y < 7; ++y) {
        rows->addStretch();
      }

      ++x;
    }
  }

  m_preset->currentIndexChanged.connect([this](int index) {
    if (!isOpen() || !m_preset->isVisible() || index <= 0 || size_t(index) > m_presets.size()) {
      return;
    }

    auto rows = commandPreset(m_presets[index - 1].commands);
    if (!rows) {
      updatePresets(index);
      return;
    }

    setOpen(false);
    presetSelected.emit(*rows);
  });

  m_tabs->currentChanged.connect([this](int index) {
    showTab(index);
  });

  m_cancel->clicked.connect([this] {
    reject();
  });

  translate();
  m_translation = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

void CommandPicker::loadPresets() {
  // Snapshot values on open. Database reloads can replace either representation.
  m_presets.clear();
  const auto* database = Database::instance();
  if (!database) {
    return;
  }

  if (const auto& documents = database->documents) {
    if (auto input = documents->find(documents->directory() / "Templates.json")) {
      const auto& root = input->value();
      auto entries = root.find("templates");
      if (entries != root.end() && entries->is_array()) {
        for (const auto& entry : *entries) {
          auto type = entry.find("type"), name = entry.find("name"), commands = entry.find("commands");
          if (type != entry.end() && *type == int(Template::TemplateType::Command) && name != entry.end() && name->is_string() && commands != entry.end() && commands->is_string()) {
            m_presets.push_back({name->get<std::string>(), commands->get<std::string>()});
          }
        }
      }

      return;
    }
  }

  if (database->templates) {
    for (const auto& entry : database->templates->templates) {
      if (entry.type() == Template::TemplateType::Command) {
        m_presets.push_back({entry.name(), entry.commands()});
      }
    }
  }
}

void CommandPicker::updatePresets(int invalid) {
  std::vector<std::string> labels{invalid ? glacier::trFormat("Invalid command preset: {}", m_presets[invalid - 1].name) : glacier::tr("Select a preset to insert into selection…")};
  for (const auto& entry : m_presets) {
    labels.push_back(entry.name);
  }

  m_preset->setItems(std::move(labels));
  m_preset->setEnabled(!m_presets.empty());
}

void CommandPicker::translate() {
  updatePresets();
  setTitle(glacier::tr("Command Window"));
  for (size_t i = 0; i < std::size(TABS); ++i) {
    m_tabs->setTabText(int(i), glacier::tr(TABS[i].label));
  }

  for (const auto& entry : m_entries) {
    entry.button->setText(m_caption(entry.code));
  }
}

void CommandPicker::focus(glacier::Widget* widget) {
  m_preset->setFocused(widget == m_preset);
  m_tabs->setFocused(widget == m_tabs);
  m_cancel->setFocused(widget == m_cancel);
  for (const auto& entry : m_entries) {
    entry.button->setFocused(widget == entry.button);
  }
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
  if (m_entries.empty()) {
    return;
  }

  m_showPresets = false;
  m_preset->hidePopup();
  m_preset->setVisible(current == 0);
  if (current == 0) {
    loadPresets();
    updatePresets();
  }

  m_mz = mz;
  m_selection = 0;
  setOpen(true);
  const auto it = std::ranges::find(m_entries, current, &Entry::code);
  if (it != m_entries.end()) {
    m_tabs->setCurrentIndex(it->tab);
  }

  showTab(m_tabs->currentIndex());
  if (it != m_entries.end() && it->button->isVisible()) {
    focus(it->button);
  }
}

void CommandPicker::navigate(int dx, int dy) {
  const auto it = std::ranges::find_if(m_entries, [](const Entry& entry) {
    return entry.button->isFocused();
  });

  if (it == m_entries.end()) {
    return;
  }

  if (it->row + dy < 0) {
    focus(m_tabs);
    return;
  }

  const Entry* best = nullptr;
  for (const auto& entry : m_entries) {
    if (!entry.button->isVisible() || entry.column != it->column + dx) {
      continue;
    }

    if (!best || std::abs(entry.row - it->row - dy) < std::abs(best->row - it->row - dy)) {
      best = &entry;
    }
  }

  if (best) {
    focus(best->button);
  }
}

void CommandPicker::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (m_preset->handlePopupEvent(event)) {
    return;
  }

  if (m_preset->isFocused() && m_preset->isEnabled() &&
      (event.type == KeyEnter || event.type == KeySpace || event.type == KeyUp || event.type == KeyDown || event.type == KeyLeft || event.type == KeyRight || event.type == KeyHome ||
       event.type == KeyEnd)) {
    m_showPresets = true;
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    return;
  }

  if (event.type == FocusLost || (event.type == MouseMove && event.leftButtonHeld == false)) {
    if (auto* button = std::exchange(m_pressed, nullptr)) {
      button->setPressed(false);
    }
  }

  if (event.type == KeyTab && event.control) {
    m_tabs->setCurrentIndex((m_tabs->currentIndex() + m_tabs->count() + (event.shift ? -1 : 1)) % m_tabs->count());
    return;
  }

  if (m_tabs->isFocused() && (event.type == KeyDown || event.type == KeyEnter || event.type == KeySpace)) {
    for (const auto& entry : m_entries) {
      if (entry.button->isVisible()) {
        focus(entry.button);
        break;
      }
    }

    return;
  }

  glacier::FocusChain chain(*this);
  if (dynamic_cast<glacier::PushButton*>(chain.current()) && (event.type == KeyLeft || event.type == KeyRight || event.type == KeyUp || event.type == KeyDown)) {
    navigate((event.type == KeyRight) - (event.type == KeyLeft), (event.type == KeyDown) - (event.type == KeyUp));
    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    for (auto* item : chain.tabStops()) {
      item->setHovered(item->geometry().contains(point));
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    chain.handleEvent(event);
    if (chain.current() == m_preset && m_preset->isEnabled() && m_preset->geometry().contains(point)) {
      m_showPresets = true;
      return;
    }

    if (auto* button = dynamic_cast<glacier::PushButton*>(chain.current())) {
      m_pressed = button;
      button->setPressed(true);
      return;
    }
  }

  if (event.type == MouseUp && event.button == 1 && m_pressed) {
    auto* button = std::exchange(m_pressed, nullptr);
    button->setPressed(false);
    if (button->geometry().contains(point)) {
      button->click();
    }

    return;
  }

  if (m_tabs->handleEvent(event)) {
    return;
  }

  if (event.type != MouseDown) {
    chain.handleEvent(event);
  }
}

void CommandPicker::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  // Keep the window stationary as translated captions and column counts vary between tabs.
  float desiredWidth = 790.f;
  for (const auto& item : m_entries) {
    desiredWidth = glacier::util::max(desiredWidth, item.button->sizeHint().width * TABS[item.tab].columns.size() + 76.f);
  }

  const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport, {desiredWidth, m_preset->isVisible() ? 496.f : 456.f});
  const auto area = contentsRect().inset(glacier::Margins::uniform(12));
  m_form->setGeometry(area);
  m_footer.layout(m_buttonRow->geometry(), {nullptr, m_cancel, nullptr});
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  glacier::Dialog::render(renderer, theme);
  if (std::exchange(m_showPresets, false)) {
    m_preset->showPopup(renderer);
  }

  m_preset->pollPopupEvents();
  m_preset->renderPopup(renderer, theme);
}
} // namespace editor
