#include "SettingsDialog.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#if ORE_COMPILE_LAYOUTS
#include <SettingsFonts.hpp>
#include <SettingsFrame.hpp>
#include <SettingsGeneral.hpp>
#include <SettingsInterface.hpp>
#include <SettingsToolbars.hpp>
#endif

#include <charconv>
#include <cmath>
#include <limits>
#include <set>

namespace editor {
using namespace glacier;
namespace {
constexpr std::array keys{"grid",           "tree_lines",   "dotted",  "rounded", "system_colors", "light", "animations",         "drop_shadows",
                          "contrast",       "dock_borders", "toolbar", "icons",   "movable",       "vsync", "pseudo_translation", "hide_disabled_values",
                          "grouped_objects"};
static_assert(keys.size() == Preferences::Count);

bool loadForm(JsonLayout& form, std::size_t index, DiagnosticBag& diagnostics) {
#if ORE_COMPILE_LAYOUTS
  const std::array layouts{&generated::SettingsFrame, &generated::SettingsGeneral, &generated::SettingsInterface, &generated::SettingsToolbars, &generated::SettingsFonts};
  return form.load(*layouts[index], diagnostics);
#else
  constexpr std::array paths{":/assets/layouts/SettingsFrame.json", ":/assets/layouts/SettingsGeneral.json", ":/assets/layouts/SettingsInterface.json", ":/assets/layouts/SettingsToolbars.json",
                             ":/assets/layouts/SettingsFonts.json"};
  const auto bytes = Resource::read(paths[index]);
  if (!bytes) {
    diagnostics.error("Cannot read {}", paths[index]);
    return false;
  }
  return form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
}

WidgetFactory::Control createSpinBox(Widget& parent, const WidgetFactory::Properties& props) {
  for (float value : {props.minimum, props.maximum, props.value, props.step}) {
    if (std::trunc(value) != value || static_cast<double>(value) < std::numeric_limits<int>::min() || static_cast<double>(value) > std::numeric_limits<int>::max())
      return {};
  }
  if (props.minimum > props.value || props.value > props.maximum || props.step < 1)
    return {};
  auto* spin = parent.emplaceChild<SpinBox>(static_cast<int>(props.minimum), static_cast<int>(props.maximum), static_cast<int>(props.value));
  spin->setSingleStep(static_cast<int>(props.step));
  return WidgetFactory::describe(*spin);
}

int integer(const Settings& settings, const char* key, int fallback, int low, int high) {
  const auto value = settings.value(key);
  int parsed = 0;
  const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
  if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed < low || parsed > high) {
    return fallback;
  }
  return parsed;
}
} // namespace

Preferences Preferences::read(const Settings& settings) {
  Preferences result;
  for (int i = 0; i < Count; ++i) {
    result.checked[i] = integer(settings, keys[i], result.checked[i], 0, 1);
  }
  result.buttonSize = integer(settings, "toolbar_button_size", result.buttonSize, 20, 64);
  result.scale = integer(settings, "ui_scale", 100, 50, 200);
  if (const auto family = settings.value("ui_font"); !family.empty())
    result.uiFont = family;
  if (const auto family = settings.value("command_font"); !family.empty())
    result.commandFont = family;
  result.uiFontSize = integer(settings, "ui_font_size", result.uiFontSize, 8, 32);
  result.commandFontSize = integer(settings, "command_font_size", result.commandFontSize, 8, 32);
  result.alignment = integer(settings, "dialog_alignment", 0, 0, 3);
  return result;
}

void Preferences::write(Settings& settings) const {
  for (int i = 0; i < Count; ++i) {
    settings.setValue(keys[i], checked[i] ? "1" : "0");
  }
  settings.setValue("toolbar_button_size", std::to_string(buttonSize));
  settings.setValue("ui_font", uiFont);
  settings.setValue("ui_font_size", std::to_string(uiFontSize));
  settings.setValue("command_font", commandFont);
  settings.setValue("command_font_size", std::to_string(commandFontSize));
  settings.setValue("ui_scale", std::to_string(scale));
  settings.setValue("dialog_alignment", std::to_string(alignment));
}

void Preferences::applyAlignment() const {
  constexpr std::array choices{DialogAlignment::Left, DialogAlignment::Center, DialogAlignment::Right};
  if (alignment >= 1 && alignment <= 3) {
    DialogButtonBox::setUserAlignment(choices[alignment - 1]);
  } else {
    DialogButtonBox::setUserAlignment({});
  }
}

bool SettingsUi::setup(Dialog& dialog) {
  frame = dialog.emplaceChild<JsonLayout>();
  frame->factory().registerType("TabWidget", [this](Widget& parent, const WidgetFactory::Properties& props) {
    auto* widget = parent.emplaceChild<TabWidget>();
    std::string_view titles = props.text;
    for (auto& page : pages) {
      const auto end = titles.find('\t');
      const auto title = titles.substr(0, end);
      if (title.empty())
        return WidgetFactory::Control{};
      const auto index = widget->addTab(&page, std::string(title));
      tabTitles[index] = title;
      titles = end == std::string_view::npos ? std::string_view{} : titles.substr(end + 1);
    }
    if (!titles.empty())
      return WidgetFactory::Control{};
    return WidgetFactory::describe(*widget);
  });
  DiagnosticBag diagnostics;
  if (!loadForm(*frame, 0, diagnostics))
    return false;
  tabs = dynamic_cast<TabWidget*>(frame->widget("tabs"));
  close = dynamic_cast<PushButton*>(frame->widget("close"));
  if (!tabs || !close || tabs->count() != static_cast<int>(pages.size())) {
    diagnostics.error("SettingsFrame requires a tab widget and a close button");
    return false;
  }
  for (std::size_t i = 0; i < pages.size(); ++i) {
    auto* form = pages[i].emplaceChild<JsonLayout>();
    if (!form->factory().find("SpinBox"))
      form->factory().registerType("SpinBox", createSpinBox);
    if (i == 3)
      form->factory().registerType<EllipsisButton>("EllipsisButton");
    if (!loadForm(*form, i + 1, diagnostics))
      return false;
    forms[i] = form;
  }
  for (int i = 0; i < Preferences::Count; ++i) {
    for (auto* form : forms) {
      if (auto* option = dynamic_cast<CheckBox*>(form->widget(keys[i]))) {
        options[i] = option;
        break;
      }
    }
    if (!options[i]) {
      diagnostics.error("Settings requires a checkbox named '{}'", keys[i]);
      return false;
    }
    clickable.push_back(options[i]);
  }
  buttonSize = dynamic_cast<SpinBox*>(forms[2]->widget("toolbar_button_size"));
  scale = dynamic_cast<SpinBox*>(forms[1]->widget("ui_scale"));
  if (!buttonSize || !scale) {
    diagnostics.error("Settings requires spin boxes for the toolbar size and UI scale");
    return false;
  }
  constexpr std::array ids{"ui_font", "command_font"};
  for (size_t i = 0; i < fonts.size(); ++i) {
    auto& controls = fonts[i];
    const std::string id = ids[i];
    controls.family = dynamic_cast<EllipsisButton*>(forms[3]->widget(id));
    controls.size = dynamic_cast<SpinBox*>(forms[3]->widget(id + "_size"));
    controls.reset = dynamic_cast<PushButton*>(forms[3]->widget(id + "_reset"));
    if (!controls.family || !controls.size || !controls.reset) {
      diagnostics.error("Missing font controls for '{}'", id);
      return false;
    }
    clickable.push_back(controls.reset);
  }
  constexpr std::array choices{"system", "left", "center", "right"};
  for (std::size_t i = 0; i < alignment.size(); ++i) {
    alignment[i] = dynamic_cast<RadioButton*>(forms[1]->widget(choices[i]));
    if (!alignment[i]) {
      diagnostics.error("Missing alignment radio button '{}'", choices[i]);
      return false;
    }
    clickable.push_back(alignment[i]);
  }
  constexpr std::array roles{"ok", "cancel", "apply"};
  for (std::size_t i = 0; i < footer.size(); ++i) {
    footer[i] = dynamic_cast<PushButton*>(frame->widget(roles[i]));
    if (!footer[i]) {
      diagnostics.error("Missing settings button '{}'", roles[i]);
      return false;
    }
    clickable.push_back(footer[i]);
  }

  // Capture the original layout text once. A locale change must preserve the
  // current page, focus and any preference edits that have not been applied.
  std::vector<std::pair<AbstractButton*, std::string>> buttons;
  for (auto* button : clickable)
    buttons.emplace_back(button, button->text());
  // A selected family is literal text and must survive language changes.
  for (const auto& font : fonts)
    clickable.push_back(font.family);
  std::vector<std::pair<Label*, std::string>> labels;
  for (auto* form : forms) {
    for (int i = 0; i < form->childCount(); ++i) {
      if (auto* label = dynamic_cast<Label*>(form->childAt(i)))
        labels.emplace_back(label, label->text());
    }
  }
  auto retranslate = [this, &dialog, buttons = std::move(buttons), labels = std::move(labels)] {
    dialog.setTitle(tr("Settings"));
    for (int i = 0; i < tabs->count(); ++i)
      tabs->setTabText(i, tr(tabTitles[i]));
    for (const auto& [button, source] : buttons)
      button->setText(tr(source));
    for (const auto& [label, source] : labels)
      label->setText(tr(source));
  };
  retranslate();
  translationChanged = translations().changed.connectScoped(std::move(retranslate));
  return true;
}

void SettingsUi::layout(Dialog& dialog, Rect area) {
  constexpr Size design{590, 410};
  dialog.layoutIn(area, design);
  const auto g = dialog.geometry();
  frame->setGeometry(g);
  auto closeRect = close->geometry();
  closeRect.x += g.width - design.width;
  close->setGeometry(closeRect);
  auto tabRect = tabs->geometry();
  tabRect.width += g.width - design.width;
  tabRect.height += g.height - design.height;
  tabs->setGeometry(tabRect);
  box.layout({g.x + 12, g.bottom() - 49, g.width - 24, 44}, footer);

  constexpr float pageInset = 26;
  constexpr float designWidth = design.width - 2 * pageInset;
  const Rect content{g.x + pageInset, g.y + 83, util::max(g.width - 2 * pageInset, 0.f), util::max(g.height - 137, 0.f)};
  for (auto* form : forms) {
    form->setGeometry(content);
    // Keep the original column proportions when the viewport constrains the dialog.
    if (content.width < designWidth) {
      const float ratio = content.width / designWidth;
      for (int i = 0; i < form->childCount(); ++i) {
        auto* widget = form->childAt(i);
        auto bounds = widget->geometry();
        if (form == forms[3] || dynamic_cast<AbstractButton*>(widget) || bounds.width == designWidth) {
          bounds.x = content.x + (bounds.x - content.x) * ratio;
          bounds.width *= ratio;
          widget->setGeometry(bounds);
        }
      }
    }
  }
}

SettingsDialog::SettingsDialog()
: Dialog("Settings") {
  setOpen(false);
  m_ready = m_ui.setup(*this);
  if (!m_ready)
    return;
  for (size_t i = 0; i < m_ui.fonts.size(); ++i) {
    m_ui.fonts[i].family->clicked.connect([this, i] { selectFont(i); });
    m_ui.fonts[i].reset->clicked.connect([this, i] {
      const Preferences defaults;
      m_ui.fonts[i].family->setText(i == 0 ? defaults.uiFont : defaults.commandFont);
      m_ui.fonts[i].size->setValue(i == 0 ? defaults.uiFontSize : defaults.commandFontSize);
    });
  }
  m_picker.accepted.connect([this] {
    const auto it = m_families.find(m_picker.selectedId());
    if (it == m_families.end())
      return;
    auto& manager = FontManager::current();
    if (manager.findFont(it->second) || manager.registerSystemFont(it->second))
      m_ui.fonts[m_activeFont].family->setText(it->second);
  });
  m_ui.close->clicked.connect([this] { reject(); });
  m_ui.footer[0]->clicked.connect([this] {
    apply();
    accept();
  });
  m_ui.footer[1]->clicked.connect([this] { reject(); });
  m_ui.footer[2]->clicked.connect([this] { apply(); });
}

void SettingsDialog::selectFont(size_t index) {
  if (m_families.empty()) {
    std::set<std::string> families;
    for (const auto& font : FontManager::systemFonts())
      if (font.regularStyle && !font.italic && !font.family.empty())
        families.insert(font.family);
    for (const auto& font : FontManager::current().registeredFonts())
      if (!font.family.empty())
        families.insert(font.family);
    for (const auto& family : families)
      m_families.emplace(int(m_families.size() + 1), family);
  }
  m_activeFont = index;
  int selected = 0;
  for (const auto& [id, name] : m_families)
    if (name == m_ui.fonts[index].family->text()) {
      selected = id;
      break;
    }
  m_picker.open(index == 0 ? tr("Interface font") : tr("Event command font"), m_families, selected, false);
}

void SettingsDialog::setFonts(const Preferences& preferences) {
  m_ui.fonts[0].family->setText(preferences.uiFont);
  m_ui.fonts[0].size->setValue(preferences.uiFontSize);
  m_ui.fonts[1].family->setText(preferences.commandFont);
  m_ui.fonts[1].size->setValue(preferences.commandFontSize);
}

void SettingsDialog::open(const Preferences& current, int page) {
  if (!m_ready)
    return;
  m_baseline = current;
  m_picker.setOpen(false);
  m_families.clear();
  setFonts(current);
  m_ui.tabs->setCurrentIndex(page);
  for (int i = 0; i < Preferences::Count; ++i) {
    m_ui.options[i]->setChecked(current.checked[i]);
  }
  m_ui.alignment[util::clamp(current.alignment, 0, 3)]->setChecked(true);
  m_ui.scale->setValue(current.scale);
  m_ui.buttonSize->setValue(current.buttonSize);
  setOpen(true);
}

Preferences SettingsDialog::draft() const {
  Preferences result;
  for (int i = 0; i < Preferences::Count; ++i) {
    result.checked[i] = m_ui.options[i]->isChecked();
  }
  for (int i = 0; i < 4; ++i) {
    if (m_ui.alignment[i]->isChecked()) {
      result.alignment = i;
    }
  }
  result.buttonSize = m_ui.buttonSize->value();
  result.scale = m_ui.scale->value();
  result.uiFont = m_ui.fonts[0].family->text();
  result.commandFont = m_ui.fonts[1].family->text();
  result.uiFontSize = m_ui.fonts[0].size->value();
  result.commandFontSize = m_ui.fonts[1].size->value();
  return result;
}

void SettingsDialog::apply() {
  const auto result = draft();
  if (result != m_baseline) {
    m_baseline = result;
    applied.emit(result);
  }
}

void SettingsDialog::layout(Rect area) {
  if (!m_ready)
    return;
  m_ui.layout(*this, area);
  m_ui.options[Preferences::Light]->setEnabled(!m_ui.options[Preferences::SystemColors]->isChecked());
  for (int i : {Preferences::Dotted, Preferences::Rounded}) {
    m_ui.options[i]->setEnabled(m_ui.options[Preferences::Guides]->isChecked());
  }
  m_ui.footer[2]->setEnabled(draft() != m_baseline);
}

void SettingsDialog::handle(render::Renderer& renderer, const render::InputEvent& e, Rect area) {
  if (!m_ready)
    return;
  if (m_picker.handle(e))
    return;
  using enum render::InputEventType;
  Vec2 point{e.x, e.y};
  if (e.type == MouseDown && e.button == 1 && m_ui.close->geometry().contains(point)) {
    reject();
    return;
  }
  if (handleMove(e, area)) {
    layout(area);
    return;
  }
  if (e.type == KeyEscape) {
    reject();
    return;
  }
  auto& page = m_ui.pages[m_ui.tabs->currentIndex()];
  FocusChain focus(page);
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
    if (m_ui.tabs->currentIndex() == 3)
      for (const auto& font : m_ui.fonts)
        if (font.size->handleClick(point))
          return;
    if ((m_ui.tabs->currentIndex() == 1 && m_ui.scale->handleClick(point)) || (m_ui.tabs->currentIndex() == 2 && m_ui.buttonSize->handleClick(point))) {
      return;
    }
  }
  if (e.type == MouseMove) {
    m_ui.close->setHovered(m_ui.close->geometry().contains(point));
    for (const auto& font : m_ui.fonts)
      font.size->handleMouseMove(point);
    m_ui.scale->handleMouseMove(point);
    m_ui.buttonSize->handleMouseMove(point);
  }
  for (auto* item : m_ui.clickable) {
    if (item->parentWidget() != m_ui.frame->rootWidget() && item->parentWidget() != m_ui.forms[m_ui.tabs->currentIndex()]->rootWidget()) {
      continue;
    }
    if (e.type == MouseMove) {
      item->setHovered(item->geometry().contains(point));
    }
    if (e.type == MouseDown && e.button == 1 && item->geometry().contains(point)) {
      item->click();
      return;
    }
  }
}

void SettingsDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!m_ready || !isOpen()) {
    return;
  }
  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
  if (m_ui.tabs->currentIndex() == 3) {
    const auto& manager = FontManager::current();
    for (size_t i = 0; i < m_ui.fonts.size(); ++i) {
      const auto& controls = m_ui.fonts[i];
      const auto* face = manager.findFont(controls.family->text());
      if (!face)
        continue;
      auto font = *face;
      font.pointSize = float(controls.size->value());
      if (i == 1) {
        font.hinting = FontHinting::Slight;
        font.supersample = true;
      }
      const auto field = controls.family->geometry();
      const Rect preview{field.x, field.bottom() + 8, controls.reset->geometry().right() - field.x, 48};
      const auto text = i == 0 ? tr("The quick brown fox jumps over the lazy dog.") : tr("Control Switches: #0001 Gate = ON");
      const auto height = renderer.measureText(text, font).height;
      renderer.pushClipRect(preview);
      renderer.drawText({preview.x, preview.y + (preview.height - height) * .5f}, text, theme.palette.textPrimary, font);
      renderer.popClipRect();
    }
  }
  m_ui.close->render(renderer, theme);
  m_picker.render(renderer, theme);
}
} // namespace editor
