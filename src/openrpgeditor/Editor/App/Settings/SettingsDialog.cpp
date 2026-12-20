#include "SettingsDialog.hpp"
#include <charconv>
namespace editor {
using namespace glacier;
namespace {
constexpr std::array keys{"grid", "tree_lines", "dotted", "rounded", "system_colors", "light", "animations", "drop_shadows", "contrast", "dock_borders", "toolbar", "icons", "movable", "vsync"};
constexpr std::array titles{"Show map grid",
                            "Show tree lines",
                            "Dotted tree lines",
                            "Rounded tree corners",
                            "Use system colors",
                            "Light theme",
                            "UI animations",
                            "Drop shadows",
                            "Automatic text contrast",
                            "System borders on floating docks",
                            "Show toolbar",
                            "Icons only",
                            "Movable toolbar",
                            "Vertical sync"};
constexpr std::array pages{0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 0};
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
  result.scale = integer(settings, "ui_scale", 100, 50, 200);
  result.alignment = integer(settings, "dialog_alignment", 0, 0, 3);
  return result;
}

void Preferences::write(Settings& settings) const {
  for (int i = 0; i < Count; ++i) {
    settings.setValue(keys[i], checked[i] ? "1" : "0");
  }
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

SettingsDialog::SettingsDialog()
: Dialog("Settings") {
  setOpen(false);
  m_tabs = emplaceChild<TabWidget>();
  for (int i = 0; i < 3; ++i) {
    m_tabs->addTab(&m_pages[i], std::array{"General", "User Interface", "Toolbars"}[i]);
  }
  for (int i = 0; i < Preferences::Count; ++i) {
    m_options[i] = m_pages[pages[i]].emplaceChild<CheckBox>(titles[i]);
    m_clickable.push_back(m_options[i]);
  }
  m_scale = m_pages[1].emplaceChild<SpinBox>(50, 200, 100);
  m_scale->setSingleStep(5);
  m_scaleLabel = m_pages[1].emplaceChild<Label>("UI scale (%)");
  m_alignmentLabel = m_pages[1].emplaceChild<Label>("Dialog button alignment");
  for (int i = 0; i < 4; ++i) {
    m_alignment[i] = m_pages[1].emplaceChild<RadioButton>(std::array{"System", "Left", "Center", "Right"}[i]);
    m_clickable.push_back(m_alignment[i]);
  }
  for (int i = 0; i < 3; ++i) {
    m_footer[i] = emplaceChild<PushButton>(std::array{"OK", "Cancel", "Apply"}[i]);
    m_footer[i]->clicked.connect([this, i] {
      if (i == 1) {
        reject();
        return;
      }
      apply();
      if (i == 0) {
        accept();
      }
    });
    m_clickable.push_back(m_footer[i]);
  }
  m_close = emplaceChild<PushButton>("×");
  m_close->clicked.connect([this] { reject(); });
}

void SettingsDialog::open(const Preferences& current, int page) {
  m_baseline = current;
  m_tabs->setCurrentIndex(page);
  for (int i = 0; i < Preferences::Count; ++i) {
    m_options[i]->setChecked(current.checked[i]);
  }
  m_alignment[current.alignment]->setChecked(true);
  m_scale->setValue(current.scale);
  setOpen(true);
}

Preferences SettingsDialog::draft() const {
  Preferences result;
  for (int i = 0; i < Preferences::Count; ++i) {
    result.checked[i] = m_options[i]->isChecked();
  }
  for (int i = 0; i < 4; ++i) {
    if (m_alignment[i]->isChecked()) {
      result.alignment = i;
    }
  }
  result.scale = m_scale->value();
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
  layoutIn(area, {590, 410});
  const auto g = geometry();
  m_close->setGeometry({g.right() - 27, g.y + 2, 24, 24});
  m_tabs->setGeometry({g.x + 10, g.y + 36, g.width - 20, g.height - 90});
  m_box.layout({g.x + 12, g.bottom() - 49, g.width - 24, 44}, m_footer);
  const float x = g.x + 26, y = g.y + 83, half = (g.width - 52) / 2;
  std::array<int, 3> rows{};
  for (int i = 0; i < Preferences::Count; ++i) {
    const int page = pages[i], n = rows[page]++;
    m_options[i]->setGeometry({x + (page == 1 ? n % 2 : 0) * half, y + (page == 1 ? n / 2 : n) * 34.f, page == 1 ? half : g.width - 52, 28});
  }
  m_options[Preferences::Light]->setEnabled(!m_options[Preferences::SystemColors]->isChecked());
  for (int i : {Preferences::Dotted, Preferences::Rounded}) {
    m_options[i]->setEnabled(m_options[Preferences::Guides]->isChecked());
  }
  m_scaleLabel->setGeometry({x, y + 108, 110, 28});
  m_scale->setGeometry({x + 114, y + 108, 110, 28});
  m_alignmentLabel->setGeometry({x, y + 155, 2 * half, 26});
  for (int i = 0; i < 4; ++i) {
    m_alignment[i]->setGeometry({x + i * half / 2, y + 185, half / 2, 28});
  }
  m_footer[2]->setEnabled(draft() != m_baseline);
}

void SettingsDialog::handle(render::Renderer& renderer, const render::InputEvent& e, Rect area) {
  using enum render::InputEventType;
  Vec2 point{e.x, e.y};
  if (e.type == MouseDown && e.button == 1 && m_close->geometry().contains(point)) {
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
  if (e.type == KeyEnter) {
    m_footer[0]->click();
    return;
  }
  auto& page = m_pages[m_tabs->currentIndex()];
  FocusChain focus(page);
  if (focus.handleEvent(renderer, e)) {
    return;
  }
  if (e.type == MouseDown && e.button == 1) {
    if (int index = m_tabs->tabAt(point); index >= 0) {
      m_tabs->setCurrentIndex(index);
      return;
    }
    if (m_tabs->currentIndex() == 1 && m_scale->handleClick(point)) {
      return;
    }
  }
  if (e.type == MouseMove) {
    m_close->setHovered(m_close->geometry().contains(point));
    m_scale->handleMouseMove(point);
  }
  for (auto* item : m_clickable) {
    if (item->parentWidget() != this && item->parentWidget() != &page) {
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
  if (!isOpen()) {
    return;
  }
  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
  m_close->render(renderer, theme);
}
} // namespace editor
