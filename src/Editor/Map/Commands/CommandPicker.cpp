#include "Editor/Map/Commands/CommandPicker.hpp"
#include <magic_enum/magic_enum.hpp>

#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/EventCode.hpp"
#include "Database/Template.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandPicker.ui.hpp"
#include "Editor/Map/Commands/CommandPickerActor.ui.hpp"
#include "Editor/Map/Commands/CommandPickerAudio.ui.hpp"
#include "Editor/Map/Commands/CommandPickerFlow.ui.hpp"
#include "Editor/Map/Commands/CommandPickerScene.ui.hpp"
#include "Editor/Map/Commands/CommandPickerScreen.ui.hpp"
#include "Editor/Map/Commands/CommandPickerSystem.ui.hpp"
#include "Editor/Map/Commands/CommandPresets.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/layout/Spring.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/input/ComboBox.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Alignment;
using glacier::Color;
using glacier::Dialog;
using glacier::FocusChain;
using glacier::JsonLayout;
using glacier::Margins;
using glacier::PushButton;
using glacier::Rect;
using glacier::SizePolicy;
using glacier::Theme;
using glacier::tr;
using glacier::translations;
using glacier::trFormat;
using glacier::Vec2;
using glacier::Widget;

namespace {
namespace generated = glacier::generated;

struct Tab {
  const char* title;
  const char* form;
  bool (FormBindings::*load)();
};

constexpr int MV_PLUGIN = magic_enum::enum_integer(EventCode::Plugin_Command_del_MV);
constexpr int MZ_PLUGIN = magic_enum::enum_integer(EventCode::Plugin_Command_del_MZ);

constexpr std::array TABS{
    Tab{.title = trNoop("Actor"), .form = "CommandPickerActor", .load = &FormBindings::load<generated::COMMAND_PICKER_ACTOR>},
    Tab{.title = trNoop("Audio"), .form = "CommandPickerAudio", .load = &FormBindings::load<generated::COMMAND_PICKER_AUDIO>},
    Tab{.title = trNoop("Flow Control"), .form = "CommandPickerFlow", .load = &FormBindings::load<generated::COMMAND_PICKER_FLOW>},
    Tab{.title = trNoop("Scene"), .form = "CommandPickerScene", .load = &FormBindings::load<generated::COMMAND_PICKER_SCENE>},
    Tab{.title = trNoop("Screen"), .form = "CommandPickerScreen", .load = &FormBindings::load<generated::COMMAND_PICKER_SCREEN>},
    Tab{.title = trNoop("System"), .form = "CommandPickerSystem", .load = &FormBindings::load<generated::COMMAND_PICKER_SYSTEM>},
};

int commandCode(std::string_view id) {
  constexpr std::string_view prefix = "command";
  if (!id.starts_with(prefix) || id.size() != prefix.size() + 3) {
    return 0;
  }

  id.remove_prefix(prefix.size());
  int code{};
  for (const char digit : id) {
    if (digit < '0' || digit > '9') {
      return 0;
    }

    code = (code * 10) + (digit - '0');
  }

  return code >= magic_enum::enum_integer(EventCode::Show_Text) && code <= MZ_PLUGIN ? code : 0;
}
} // namespace

CommandPicker::CommandPicker(Caption caption)
: Dialog(tr("Command Window"))
, m_caption(caption)
, m_form(emplaceChild<JsonLayout>()) {
  setOpen(false);
  FormBindings shell(*m_form, "CommandPicker");
  if (!shell.load<generated::COMMAND_PICKER>()) {
    return;
  }

  shell.bind(m_preset, "commandPreset");
  shell.bind(m_tabs, "commandTabs");
  shell.bind(m_buttonRow, "footer");
  shell.bind(m_cancel, "cancel");
  if (!shell.valid()) {
    return;
  }

  for (const auto& tab : TABS) {
    auto* page = m_tabs->emplaceChild<JsonLayout>();
    FormBindings form(*page, tab.form);
    if (!(form.*tab.load)() || !bindPage(*page)) {
      m_entries.clear();
      glacier::DiagnosticBag diagnostics;
      diagnostics.error("{}", trFormat("Could not load the {} command page.", tab.form));
      return;
    }

    m_tabs->addTab(page, tr(tab.title));
  }

  m_preset->currentIndexChanged.connect([this](int index) {
    if (!isOpen() || !m_preset->isVisible() || index <= 0 || static_cast<std::size_t>(index) > m_presets.size()) {
      return;
    }

    const auto& preset = m_presets.at(static_cast<std::size_t>(index - 1));
    auto rows = commandPreset(preset.commands);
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
  m_translation = translations().changed.connectScoped([this] {
    translate();
  });
}

bool CommandPicker::bindPage(const JsonLayout& page) {
  if (page.rootWidget() == nullptr) {
    return false;
  }

  const auto* columns = dynamic_cast<const glacier::HBoxLayout*>(page.rootWidget()->layout());
  if (columns == nullptr || columns->items().empty()) {
    return false;
  }

  const auto tab = m_tabs->count();
  int column = 0;
  for (const auto& group : columns->items()) {
    const auto* rows = group.widget == nullptr ? nullptr : dynamic_cast<const glacier::VBoxLayout*>(group.widget->layout());
    if (rows == nullptr || rows->items().empty()) {
      return false;
    }

    group.widget->setSizePolicy(SizePolicy::Ignored, SizePolicy::Expanding);
    int row = 0;
    for (const auto& cell : rows->items()) {
      if (dynamic_cast<const glacier::Spring*>(cell.widget) != nullptr) {
        ++row;
        continue;
      }

      auto* button = dynamic_cast<PushButton*>(cell.widget);
      if (button == nullptr) {
        return false;
      }

      const int code = commandCode(button->objectName());
      if (code == magic_enum::enum_integer(EventCode::Event_Dummy) || std::ranges::contains(m_entries, code, &Entry::code)) {
        return false;
      }

      button->setSizePolicy(SizePolicy::Ignored, SizePolicy::Ignored);
      button->setIcon(ResourceManager::instance()->loadEditorTexture(commandIconPath(code)));
      button->setIconSize({.width = 18, .height = 18});
      button->setTextAlignment(Alignment::Leading);
      button->clicked.connect([this, code, button] {
        if (button->isVisible() && isOpen()) {
          m_selection = code;
          accept();
        }
      });

      m_entries.push_back({.code = code, .tab = tab, .column = column, .row = row, .columns = static_cast<int>(columns->items().size()), .button = button});
      // The two plugin commands occupy the same row. Only one is visible.
      if (code != MV_PLUGIN) {
        ++row;
      }
    }

    ++column;
  }

  return true;
}

void CommandPicker::loadPresets() {
  // Snapshot values on open. Database reloads can replace either representation.
  m_presets.clear();
  const auto* database = Database::instance();
  if (database == nullptr) {
    return;
  }

  if (const auto& documents = database->documents) {
    if (const auto input = documents->find(documents->directory() / extensionFiles::TEMPLATES)) {
      const auto& root = input->value();
      const auto entries = root.find("templates");
      if (entries != root.end() && entries->is_array()) {
        for (const auto& entry : *entries) {
          const auto type = entry.find("type");
          const auto name = entry.find("name");
          const auto commands = entry.find("commands");
          if (type != entry.end() && *type == static_cast<int>(Template::TemplateType::Command) && name != entry.end() && name->is_string() && commands != entry.end() && commands->is_string()) {
            m_presets.push_back({.name = name->get<std::string>(), .commands = commands->get<std::string>()});
          }
        }
      }

      return;
    }
  }

  if (database->templates) {
    for (const auto& entry : database->templates->templates) {
      if (entry.type() == Template::TemplateType::Command) {
        m_presets.push_back({.name = entry.name(), .commands = entry.commands()});
      }
    }
  }
}

void CommandPicker::updatePresets(int invalid) {
  std::vector<std::string> labels{invalid > 0 ? trFormat("Invalid command preset: {}", m_presets.at(static_cast<std::size_t>(invalid - 1)).name) : tr("Select a preset to insert into selection…")};
  for (const auto& entry : m_presets) {
    labels.push_back(entry.name);
  }

  m_preset->setItems(std::move(labels));
  m_preset->setEnabled(!m_presets.empty());
}

void CommandPicker::translate() {
  updatePresets();
  setTitle(tr("Command Window"));
  int index = 0;
  for (const auto& tab : TABS) {
    m_tabs->setTabText(index++, tr(tab.title));
  }

  for (const auto& entry : m_entries) {
    entry.button->setText(m_caption(entry.code));
  }
}

void CommandPicker::focus(Widget* widget) {
  m_preset->setFocused(widget == m_preset);
  m_tabs->setFocused(widget == m_tabs);
  m_cancel->setFocused(widget == m_cancel);
  for (const auto& entry : m_entries) {
    entry.button->setFocused(widget == entry.button);
  }
}

void CommandPicker::showTab(int index) {
  for (const auto& entry : m_entries) {
    entry.button->setVisible(entry.tab == index && entry.code != (m_mz ? MV_PLUGIN : MZ_PLUGIN));
    entry.button->setHovered(false);
    entry.button->setPressed(false);
  }

  m_cancel->setPressed(false);
  m_cancel->setHovered(false);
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

    if (best == nullptr || util::abs(entry.row - it->row - dy) < util::abs(best->row - it->row - dy)) {
      best = &entry;
    }
  }

  if (best != nullptr) {
    focus(best->button);
  }
}

void CommandPicker::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  const bool lost = (event.type == MouseMove || event.type == MouseLeave) && event.leftButtonHeld == false;
  if (lost || event.type == FocusLost || event.type == KeyEscape || event.type == MouseDown) {
    if (auto* button = std::exchange(m_pressed, nullptr)) {
      button->setPressed(false);
    }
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

  if (handleMove(event, m_bounds.width > 0 ? m_bounds : viewport)) {
    return;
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

  FocusChain chain(*this);
  if (dynamic_cast<PushButton*>(chain.current()) != nullptr && (event.type == KeyLeft || event.type == KeyRight || event.type == KeyUp || event.type == KeyDown)) {
    if (event.type == KeyLeft || event.type == KeyRight) {
      navigate((event.type == KeyRight) != isRightToLeft() ? 1 : -1, 0);
    } else {
      navigate(0, event.type == KeyDown ? 1 : -1);
    }

    return;
  }

  const Vec2 point{.x = event.x, .y = event.y};
  if (event.type == MouseMove || event.type == MouseLeave || event.type == FocusLost) {
    for (auto* item : chain.tabStops()) {
      item->setHovered(event.type == MouseMove && item->geometry().contains(point));
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    chain.handleEvent(event);
    if (chain.current() == m_preset && m_preset->isEnabled() && m_preset->geometry().contains(point)) {
      m_showPresets = true;
      return;
    }

    if (auto* button = dynamic_cast<PushButton*>(chain.current()); button != nullptr && button->geometry().contains(point)) {
      m_pressed = button;
      button->setPressed(true);
      return;
    }
  }

  if (event.type == MouseUp && event.button == 1 && m_pressed != nullptr) {
    auto* button = std::exchange(m_pressed, nullptr);
    button->setPressed(false);
    if (button->isFocused() && button->isVisible() && button->isEnabled() && button->geometry().contains(point)) {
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

void CommandPicker::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen()) {
    return;
  }

  m_bounds = renderer.currentClipRect();
  // Keep the window stationary as translated captions and column counts vary between tabs.
  float desiredWidth = 790.F;
  for (const auto& item : m_entries) {
    desiredWidth = util::max(desiredWidth, (item.button->sizeHint().width * static_cast<float>(item.columns)) + 76.F);
  }

  layoutIn(m_bounds, {.width = desiredWidth, .height = m_preset->isVisible() ? 496.F : 456.F});
  const auto area = contentsRect().inset(Margins::uniform(12));
  m_form->setGeometry(area);
  m_footer.layout(m_buttonRow->geometry(), {nullptr, m_cancel, nullptr});
  renderer.drawRectFilled(m_bounds, Color::fromHex(0, .3F));
  Dialog::render(renderer, theme);
  if (std::exchange(m_showPresets, false)) {
    m_preset->showPopup(renderer);
  }

  m_preset->pollPopupEvents();
  m_preset->renderPopup(renderer, theme);
}
} // namespace editor
