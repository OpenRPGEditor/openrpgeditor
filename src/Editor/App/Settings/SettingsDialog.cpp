#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"
#include <array>
#endif

#include "SettingsDialog.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/Project/ProjectFonts.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/App/Settings/SettingsFonts.ui.hpp"
#include "Editor/App/Settings/SettingsFrame.ui.hpp"
#include "Editor/App/Settings/SettingsGeneral.ui.hpp"
#include "Editor/App/Settings/SettingsInterface.ui.hpp"
#include "Editor/App/Settings/SettingsToolbars.ui.hpp"
#endif

#include <charconv>
#include <cmath>
#include <limits>
#include <set>

namespace editor {
namespace {
constexpr std::array KEYS{"grid",
                          "tree_lines",
                          "dotted",
                          "rounded",
                          "system_colors",
                          "light",
                          "animations",
                          "drop_shadows",
                          "contrast",
                          "dock_borders",
                          "toolbar",
                          "icons",
                          "movable",
                          "vsync",
                          "pseudo_translation",
                          "hide_disabled_values",
                          "grouped_objects",
                          "project_font_fallback"};
static_assert(KEYS.size() == Preferences::Count);

bool loadForm(glacier::JsonLayout& form, std::size_t index, glacier::DiagnosticBag& diagnostics) {
#if ORE_COMPILE_LAYOUTS
  const std::array layouts{
      &glacier::generated::SETTINGS_FRAME, &glacier::generated::SETTINGS_GENERAL, &glacier::generated::SETTINGS_INTERFACE, &glacier::generated::SETTINGS_TOOLBARS, &glacier::generated::SETTINGS_FONTS,
  };
  return form.load(*layouts[index], diagnostics);
#else
  constexpr std::array paths{":/assets/layouts/SettingsFrame.json", ":/assets/layouts/SettingsGeneral.json", ":/assets/layouts/SettingsInterface.json", ":/assets/layouts/SettingsToolbars.json",
                             ":/assets/layouts/SettingsFonts.json"};
  const auto bytes = glacier::Resource::read(paths.at(index));
  if (!bytes) {
    diagnostics.error("{}", glacier::trFormat("Cannot read {}", paths.at(index)));
    return false;
  }

  return form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
}

int integer(const glacier::Settings& settings, const char* key, int fallback, int low, int high) {
  const auto value = settings.value(key);
  int parsed = 0;
  const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
  if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed < low || parsed > high) {
    return fallback;
  }

  return parsed;
}
} // namespace

Preferences Preferences::read(const glacier::Settings& settings) {
  Preferences result;
  for (int i = 0; i < Count; ++i) {
    result.checked[i] = integer(settings, KEYS[i], result.checked[i], 0, 1);
  }

  result.buttonSize = integer(settings, "toolbar_button_size", result.buttonSize, 20, 64);
  result.scale = integer(settings, "ui_scale", 100, 50, 200);
  if (const auto family = settings.value("ui_font"); !family.empty()) {
    result.uiFont = family;
  }

  if (const auto family = settings.value("command_font"); !family.empty()) {
    result.commandFont = family;
  }

  result.uiFontSize = integer(settings, "ui_font_size", result.uiFontSize, 8, 32);
  result.commandFontSize = integer(settings, "command_font_size", result.commandFontSize, 8, 32);
  result.alignment = integer(settings, "dialog_alignment", 0, 0, 3);
  return result;
}

void Preferences::write(glacier::Settings& settings) const {
  for (int i = 0; i < Count; ++i) {
    settings.setValue(KEYS[i], checked[i]);
  }

  settings.setValue("toolbar_button_size", buttonSize);
  settings.setValue("ui_font", uiFont);
  settings.setValue("ui_font_size", uiFontSize);
  settings.setValue("command_font", commandFont);
  settings.setValue("command_font_size", commandFontSize);
  settings.setValue("ui_scale", scale);
  settings.setValue("dialog_alignment", alignment);
}

static std::optional<glacier::DialogAlignment> buttonAlignment(int alignment) {
  constexpr std::array choices{glacier::DialogAlignment::Left, glacier::DialogAlignment::Center, glacier::DialogAlignment::Right};
  if (alignment >= 1 && alignment <= 3) {
    return choices[alignment - 1];
  }

  return {};
}

void Preferences::applyAlignment() const {
  glacier::DialogButtonBox::setUserAlignment(buttonAlignment(alignment));
}

int SettingsUi::alignmentIndex() const {
  for (size_t i = 0; i < alignment.size(); ++i) {
    if (alignment[i]->isChecked()) {
      return static_cast<int>(i);
    }
  }

  return 0;
}

bool SettingsUi::setup(glacier::Dialog& dialog) {
  frame = dialog.emplaceChild<glacier::JsonLayout>();
  frame->factory().overrideCreator("TabWidget", [this](glacier::Widget& parent, const glacier::WidgetFactory::Properties& props) {
    auto* widget = parent.emplaceChild<glacier::TabWidget>();
    std::string_view titles = props.text;
    for (auto& page : pages) {
      const auto end = titles.find('\t');
      const auto title = titles.substr(0, end);
      if (title.empty()) {
        return glacier::WidgetFactory::Control{};
      }

      const auto index = widget->addTab(&page, std::string(title));
      tabTitles[index] = title;
      titles = end == std::string_view::npos ? std::string_view{} : titles.substr(end + 1);
    }

    if (!titles.empty()) {
      return glacier::WidgetFactory::Control{};
    }

    return glacier::WidgetFactory::describe(*widget);
  });

  glacier::DiagnosticBag diagnostics;
  if (!loadForm(*frame, 0, diagnostics)) {
    return false;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*frame, "SettingsFrame");
#endif
  tabs = dynamic_cast<glacier::TabWidget*>(frame->widget("tabs"));
  if (!tabs || tabs->count() != static_cast<int>(pages.size())) {
    diagnostics.error("{}", glacier::tr("SettingsFrame requires a tab widget with all settings pages"));
    return false;
  }

  for (std::size_t i = 0; i < pages.size(); ++i) {
    auto* form = pages[i].emplaceChild<glacier::JsonLayout>();
    if (i == 3) {
      form->factory().registerType<EllipsisButton>("EllipsisButton");
    }

    if (!loadForm(*form, i + 1, diagnostics)) {
      return false;
    }
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*form, std::array{"SettingsGeneral", "SettingsInterface", "SettingsToolbars", "SettingsFonts"}[i]);
#endif
    forms[i] = form;
  }

  for (int i = 0; i < Preferences::Count; ++i) {
    for (auto* form : forms) {
      if (auto* option = dynamic_cast<glacier::CheckBox*>(form->widget(KEYS[i]))) {
        options[i] = option;
        break;
      }
    }

    if (!options[i]) {
      diagnostics.error("{}", glacier::trFormat("Settings requires a checkbox named '{}'", KEYS[i]));
      return false;
    }

    clickable.push_back(options[i]);
  }

  buttonSize = dynamic_cast<glacier::SpinBox*>(forms[2]->widget("toolbar_button_size"));
  scale = dynamic_cast<glacier::SpinBox*>(forms[1]->widget("ui_scale"));
  if (!buttonSize || !scale) {
    diagnostics.error("{}", glacier::tr("Settings requires spin boxes for the toolbar size and UI scale"));
    return false;
  }

  constexpr std::array ids{"ui_font", "command_font"};
  for (size_t i = 0; i < fonts.size(); ++i) {
    auto& controls = fonts[i];
    const std::string id = ids[i];
    controls.family = dynamic_cast<EllipsisButton*>(forms[3]->widget(id));
    controls.size = dynamic_cast<glacier::SpinBox*>(forms[3]->widget(id + "_size"));
    controls.reset = dynamic_cast<glacier::PushButton*>(forms[3]->widget(id + "_reset"));
    if (!controls.family || !controls.size || !controls.reset) {
      diagnostics.error("{}", glacier::trFormat("Missing font controls for '{}'", id));
      return false;
    }

    clickable.push_back(controls.reset);
  }

  constexpr std::array choices{"system", "left", "center", "right"};
  for (std::size_t i = 0; i < alignment.size(); ++i) {
    alignment[i] = dynamic_cast<glacier::RadioButton*>(forms[1]->widget(choices[i]));
    if (!alignment[i]) {
      diagnostics.error("{}", glacier::trFormat("Missing alignment radio button '{}'", choices[i]));
      return false;
    }

    clickable.push_back(alignment[i]);
  }

  constexpr std::array roles{"ok", "cancel", "apply"};
  for (std::size_t i = 0; i < footer.size(); ++i) {
    footer[i] = dynamic_cast<glacier::PushButton*>(frame->widget(roles[i]));
    if (!footer[i]) {
      diagnostics.error("{}", glacier::trFormat("Missing settings button '{}'", roles[i]));
      return false;
    }

    clickable.push_back(footer[i]);
  }

  // JsonLayout owns the translated captions. Selected font names stay literal.
  for (const auto& font : fonts) {
    clickable.push_back(font.family);
  }

  auto retranslate = [this, &dialog] {
    dialog.setTitle(glacier::tr("Settings"));
    for (int i = 0; i < tabs->count(); ++i) {
      tabs->setTabText(i, glacier::tr(tabTitles[i]));
    }
  };

  retranslate();
  translationChanged = glacier::translations().changed.connectScoped(std::move(retranslate));
  return true;
}

void SettingsUi::layout(glacier::Dialog& dialog, glacier::Rect area) {
  constexpr glacier::Size design{590, 410};
  dialog.layoutIn(area, design);
  const auto g = dialog.geometry();
  frame->setGeometry(g);
  auto tabRect = tabs->geometry();
  tabRect.width += g.width - design.width;
  tabRect.height += g.height - design.height;
  tabs->setGeometry(tabRect);
  box.previewAlignment({g.x + 12, g.bottom() - 49, g.width - 24, 44}, footer, buttonAlignment(alignmentIndex()));

  constexpr float pageInset = 26;
  constexpr float designWidth = design.width - 2 * pageInset;
  const glacier::Rect content{g.x + pageInset, g.y + 83, glacier::util::max(g.width - 2 * pageInset, 0.f), glacier::util::max(g.height - 137, 0.f)};
  for (auto* form : forms) {
    // Keep the authored coordinates while reserving room for the outer focus rings.
    constexpr float focusMargin = 3;
    form->setGeometry({content.x - focusMargin, content.y - focusMargin, content.width + 2 * focusMargin, content.height + 2 * focusMargin});
    form->rootWidget()->setGeometry(content);
    // Keep the original column proportions when the viewport constrains the dialog.
    if (content.width < designWidth) {
      const float ratio = content.width / designWidth;
      for (int i = 0; i < form->childCount(); ++i) {
        auto* widget = form->childAt(i);
        auto bounds = widget->geometry();
        if (form == forms[3] || dynamic_cast<glacier::AbstractButton*>(widget) || bounds.width == designWidth) {
          bounds.x = content.x + (bounds.x - content.x) * ratio;
          bounds.width *= ratio;
          widget->setGeometry(bounds);
        }
      }
    }
  }
}

SettingsDialog::SettingsDialog()
: glacier::Dialog(glacier::tr("Settings")) {
  setOpen(false);
  m_ready = m_ui.setup(*this);
  if (!m_ready) {
    return;
  }

  for (size_t i = 0; i < m_ui.fonts.size(); ++i) {
    m_ui.fonts[i].family->clicked.connect([this, i] {
      selectFont(i);
    });

    m_ui.fonts[i].reset->clicked.connect([this, i] {
      const Preferences defaults;
      m_ui.fonts[i].family->setText(i == 0 ? defaults.uiFont : defaults.commandFont);
      m_ui.fonts[i].size->setValue(i == 0 ? defaults.uiFontSize : defaults.commandFontSize);
    });
  }

  m_picker.accepted.connect([this] {
    const auto it = m_families.find(m_picker.selectedId());
    if (it == m_families.end()) {
      return;
    }

    auto& manager = glacier::FontManager::current();
    if (manager.findFont(it->second) || manager.registerSystemFont(it->second)) {
      m_ui.fonts[m_activeFont].family->setText(it->second);
    }
  });

  m_ui.footer[0]->clicked.connect([this] {
    apply();
    accept();
  });

  m_ui.footer[1]->clicked.connect([this] {
    reject();
  });

  m_ui.footer[2]->clicked.connect([this] {
    apply();
  });
}

void SettingsDialog::selectFont(size_t index) {
  if (m_families.empty()) {
    std::set<std::string> families;
    for (const auto& font : glacier::FontManager::systemFonts()) {
      if (font.regularStyle && !font.italic && !font.family.empty()) {
        families.insert(font.family);
      }
    }

    for (const auto& font : glacier::FontManager::current().registeredFonts()) {
      if (!font.family.empty() && !ProjectFonts::isAlias(font.family)) {
        families.insert(font.family);
      }
    }

    for (const auto& family : families) {
      m_families.emplace(int(m_families.size() + 1), family);
    }
  }

  m_activeFont = index;
  int selected = 0;
  for (const auto& [id, name] : m_families) {
    if (name == m_ui.fonts[index].family->text()) {
      selected = id;
      break;
    }
  }

  m_picker.open(index == 0 ? glacier::tr("Interface font") : glacier::tr("Event command font"), m_families, selected, false);
}

void SettingsDialog::setFonts(const Preferences& preferences) {
  m_ui.fonts[0].family->setText(preferences.uiFont);
  m_ui.fonts[0].size->setValue(preferences.uiFontSize);
  m_ui.fonts[1].family->setText(preferences.commandFont);
  m_ui.fonts[1].size->setValue(preferences.commandFontSize);
}

void SettingsDialog::open(const Preferences& current, int page) {
  if (!m_ready) {
    return;
  }

  for (auto* item : m_ui.clickable) {
    item->setPressed(false);
  }

  m_baseline = current;
  m_picker.setOpen(false);
  m_families.clear();
  setFonts(current);
  m_ui.tabs->setCurrentIndex(page);
  for (int i = 0; i < Preferences::Count; ++i) {
    m_ui.options[i]->setChecked(current.checked[i]);
  }

  m_ui.alignment[glacier::util::clamp(current.alignment, 0, 3)]->setChecked(true);
  m_ui.scale->setValue(current.scale);
  m_ui.buttonSize->setValue(current.buttonSize);
  setOpen(true);
}

Preferences SettingsDialog::draft() const {
  Preferences result;
  for (int i = 0; i < Preferences::Count; ++i) {
    result.checked[i] = m_ui.options[i]->isChecked();
  }

  result.alignment = m_ui.alignmentIndex();
  result.buttonSize = m_ui.buttonSize->value();
  result.scale = m_ui.scale->value();
  result.uiFont = m_ui.fonts[0].family->text();
  result.commandFont = m_ui.fonts[1].family->text();
  result.uiFontSize = m_ui.fonts[0].size->value();
  result.commandFontSize = m_ui.fonts[1].size->value();
  return result;
}

void SettingsDialog::setAppliedVSync(bool enabled) {
  if (!m_ready || !isOpen()) {
    return;
  }

  m_baseline.checked[Preferences::VSync] = enabled;
  m_ui.options[Preferences::VSync]->setChecked(enabled);
}

void SettingsDialog::apply() {
  const auto result = draft();
  if (result != m_baseline) {
    m_baseline = result;
    applied.emit(result);
  }
}

void SettingsDialog::layout(glacier::Rect area) {
  if (!m_ready) {
    return;
  }

  m_ui.layout(*this, area);
  m_ui.options[Preferences::Light]->setEnabled(!m_ui.options[Preferences::SystemColors]->isChecked());
  for (int i : {Preferences::Dotted, Preferences::Rounded}) {
    m_ui.options[i]->setEnabled(m_ui.options[Preferences::Guides]->isChecked());
  }

  const bool changed = draft() != m_baseline;
  setModifiedTitle(*this, changed);
  m_ui.footer[2]->setEnabled(changed);
}

void SettingsDialog::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& e, glacier::Rect area) {
  if (!m_ready) {
    return;
  }

  if (m_picker.handle(e)) {
    return;
  }

  using enum glacier::render::InputEventType;
  glacier::Vec2 point{e.x, e.y};
  if (handleMove(e, area)) {
    layout(area);
    return;
  }

  if (e.type == KeyEscape) {
    reject();
    return;
  }

  auto& page = m_ui.pages[m_ui.tabs->currentIndex()];
  glacier::FocusChain focus(page);
  if (focus.handleEvent(renderer, e)) {
    return;
  }

  if (e.type == KeyEnter) {
    m_ui.footer[0]->click();
    return;
  }

  if (e.type == MouseDown && e.button == 1) {
    if (int index = m_ui.tabs->tabAt(point); index >= 0) {
      m_ui.tabs->setCurrentIndex(index);
      return;
    }

    if (m_ui.tabs->currentIndex() == 3) {
      for (const auto& font : m_ui.fonts) {
        if (font.size->handleClick(point)) {
          return;
        }
      }
    }

    if ((m_ui.tabs->currentIndex() == 1 && m_ui.scale->handleClick(point)) || (m_ui.tabs->currentIndex() == 2 && m_ui.buttonSize->handleClick(point))) {
      return;
    }
  }

  for (auto* item : m_ui.clickable) {
    if (item->parentWidget() != m_ui.frame->rootWidget() && item->parentWidget() != m_ui.forms[m_ui.tabs->currentIndex()]->rootWidget()) {
      continue;
    }

    if (handleButton(*item, e)) {
      return;
    }
  }
}

void SettingsDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m_ready || !isOpen()) {
    return;
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
  if (m_ui.tabs->currentIndex() == 3) {
    const auto& manager = glacier::FontManager::current();
    for (size_t i = 0; i < m_ui.fonts.size(); ++i) {
      const auto& controls = m_ui.fonts[i];
      const auto* face = manager.findFont(controls.family->text());
      if (!face) {
        continue;
      }

      auto font = *face;
      font.pointSize = float(controls.size->value());
      if (i == 1) {
        font.hinting = glacier::FontHinting::Slight;
        font.supersample = true;
      }

      const auto field = controls.family->geometry();
      const glacier::Rect preview{field.x, field.bottom() + 8, controls.reset->geometry().right() - field.x, 48};
      const auto text = i == 0 ? glacier::tr("The quick brown fox jumps over the lazy dog.") : glacier::tr("Control Switches: #0001 Gate = ON");
      const auto height = renderer.measureText(text, font).height;
      renderer.pushClipRect(preview);
      renderer.drawText({preview.x, preview.y + (preview.height - height) * .5f}, text, theme.palette.textPrimary, font);
      renderer.popClipRect();
    }
  }

  m_picker.render(renderer, theme);
}
} // namespace editor
