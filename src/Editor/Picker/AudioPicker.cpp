#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
namespace editor {
using namespace glacier;
namespace {
namespace fs = std::filesystem;
struct Parameter {
  const char* key;
  const char* caption;
  int minimum;
  int maximum;
  int initial;
};
constexpr Parameter params[] = {{"volume", trNoop("Volume (%)"), 0, 100, 90}, {"pitch", trNoop("Pitch (%)"), 50, 150, 100}, {"pan", trNoop("Pan"), -100, 100, 0}};
constexpr const char* folders[] = {"bgm", "bgs", "me", "se"};
constexpr const char* titles[] = {trNoop("Select BGM"), trNoop("Select BGS"), trNoop("Select ME"), trNoop("Select SE")};
} // namespace
AudioPicker::AudioPicker()
: Dialog("") {
  setOpen(false);
  setMovable(true);
  m_list = emplaceChild<ListWidget>();
  m_list->setObjectName("audioFiles");
  m_list->rowSelected.connect([this](int row) {
    if (!m_loading && row >= 0)
      select(row);
  });
  m_play = emplaceChild<PushButton>();
  m_play->setObjectName("play");
  m_play->clicked.connect([this] { play(); });
  m_stop = emplaceChild<PushButton>();
  m_stop->setObjectName("stop");
  m_stop->clicked.connect([this] { m_sound.stop(); });
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    const auto& p = params[i];
    m_labels[i] = emplaceChild<Label>();
    auto* dial = m_dials[i] = emplaceChild<Dial>();
    dial->setObjectName(std::string(p.key) + "Dial");
    dial->setRange(float(p.minimum), float(p.maximum));
    dial->setValue(float(p.initial));
    m_labels[i]->setBuddy(dial);
    auto* spin = m_numbers[i] = emplaceChild<SpinBox>(p.minimum, p.maximum, p.initial);
    spin->setObjectName(p.key);
    dial->valueChanged.connect([spin, dial](float v) {
      const int value = int(std::round(v));
      spin->setValue(value);
      if (v != float(value))
        dial->setValue(float(value));
    });
    spin->valueChanged.connect([this, i](int v) {
      m_dials[i]->setValue(float(v));
      if (!m_loading) {
        m_audio[params[i].key] = v;
        adjust();
      }
    });
  }
  m_status = emplaceChild<Label>();
  m_buttons[0] = emplaceChild<PushButton>();
  m_buttons[1] = emplaceChild<PushButton>();
  m_buttons[0]->clicked.connect([this] { accept(); });
  m_buttons[1]->clicked.connect([this] { reject(); });
  finished.connect([this](DialogCode) {
    m_sound = Sound{};
    releaseDial();
  });
  m_translationChange = translations().changed.connectScoped([this] { translate(); });
}
void AudioPicker::releaseDial() {
  if (auto* dial = std::exchange(m_drag, nullptr))
    dial->setPressed(false);
}

void AudioPicker::open(AudioCategory category, const nlohmann::ordered_json& audio) {
  m_loading = true;
  releaseDial();
  m_category = category;
  m_audio = audio.is_object() ? audio : nlohmann::ordered_json::object();
  const auto name = m_audio.find("name");
  const auto current = name != m_audio.end() && name->is_string() ? name->get<std::string>() : std::string{};
  m_files.clear();
  const auto& root = ResourceManager::instance()->audioPath();
  if (!root.empty()) {
    const auto base = root / folders[size_t(category)];
    std::error_code ec;
    for (fs::recursive_directory_iterator it(base, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
      std::error_code error;
      if (!it->is_regular_file(error))
        continue;
      const auto& path = it->path();
      auto ext = path.extension().string();
      std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      if (ext != ".ogg" && ext != ".m4a" && ext != ".wav" && ext != ".mp3" && ext != ".flac")
        continue;
      const auto key = path.lexically_relative(base).replace_extension().generic_string();
      if (ext == ".ogg" || !m_files.contains(key))
        m_files[key] = path;
    }
  }
  // Preserve missing references, but only play files discovered inside this category.
  if (!current.empty())
    m_files.try_emplace(current);
  m_list->clear();
  m_list->addItem("");
  int selected = 0;
  for (const auto& [key, path] : m_files) {
    if (key == current)
      selected = m_list->count();
    m_list->addItem(key);
  }
  m_list->setCurrentRow(selected);
  select(selected);
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    const auto& p = params[i];
    const auto value = m_audio.find(p.key);
    const int v = value != m_audio.end() && value->is_number() ? int(std::clamp(value->get<double>(), double(p.minimum), double(p.maximum))) : p.initial;
    m_numbers[i]->setValue(v);
    m_dials[i]->setValue(float(v));
    if (value == m_audio.end())
      m_audio[p.key] = v;
  }
  m_loading = false;
  m_baseline = m_audio;
  setOpen(true);
  for (auto* item : FocusChain(*this).tabStops())
    item->setFocused(item == m_list);
}
void AudioPicker::select(int row) {
  m_sound = Sound{};
  m_failed = false;
  const std::string name = row ? std::string(m_list->currentText()) : "";
  m_audio["name"] = name;
  const auto it = m_files.find(name);
  m_play->setEnabled(it != m_files.end() && !it->second.empty());
  translate();
}
void AudioPicker::translate() {
  setTitle(tr(titles[size_t(m_category)]));
  if (m_list->count())
    m_list->setCellText(0, 0, tr("(None)"));
  m_play->setText(tr("Play"));
  m_stop->setText(tr("Stop"));
  for (size_t i = 0; i < m_labels.size(); ++i)
    m_labels[i]->setText(tr(params[i].caption));
  m_buttons[0]->setText(tr("OK"));
  m_buttons[1]->setText(tr("Cancel"));
  m_status->setText(m_failed ? tr("Unable to play audio.") : m_list->currentRow() > 0 && !m_play->isEnabled() ? tr("Audio file not found.") : "");
}
void AudioPicker::adjust() {
  m_sound.setVolume(float(m_numbers[0]->value()));
  m_sound.setPitch(m_numbers[1]->value() / 100.f);
  m_sound.setPan(m_numbers[2]->value() / 100.f);
}
void AudioPicker::play() {
  if (!m_play->isEnabled())
    return;
  const auto it = m_files.find(m_list->currentText());
  if (it == m_files.end())
    return;
  if (!AudioDevice::initialize()) {
    m_failed = true;
    translate();
    return;
  }
  m_sound = Sound(ResourceManager::instance()->loadSound(it->second));
  adjust();
  m_sound.play();
  m_failed = !m_sound.isPlaying();
  translate();
}
void AudioPicker::handle(const render::InputEvent& event, Rect viewport) {
  if (!isOpen())
    return;
  using enum render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (handleMove(event, viewport) || handleViewScrollBars(event, {m_list}))
    return;
  if (event.type == MouseUp || event.type == FocusLost || (event.type == MouseMove && event.leftButtonHeld == false))
    releaseDial();
  if (event.type == MouseWheel) {
    for (auto* dial : m_dials) {
      if (dial->geometry().contains(m_pointer)) {
        dial->setValue(dial->value() + std::round(event.y));
        return;
      }
    }
  }
  if (event.type == MouseWheel && m_list->geometry().contains(m_pointer)) {
    m_list->handleWheel(event.y, m_pointer);
    return;
  }
  FocusChain focus(*this);
  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
    if (m_drag) {
      m_drag->setValueFromPoint(point);
      return;
    }
    m_list->handleMouseMove(point);
    for (auto* spin : m_numbers)
      spin->handleMouseMove(point);
    for (auto* item : focus.tabStops())
      item->setHovered(item->geometry().contains(point));
  }
  if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    auto* item = focus.current();
    if (!item || !item->geometry().contains(point))
      return;
    if (item == m_list) {
      m_list->handleClick(point);
      if (event.clicks >= 2)
        play();
    } else if (auto* button = dynamic_cast<AbstractButton*>(item))
      button->click();
    else if (auto* spin = dynamic_cast<SpinBox*>(item))
      spin->handleClick(point);
    else if (auto* dial = dynamic_cast<Dial*>(item)) {
      releaseDial();
      m_drag = dial;
      dial->setPressed(true);
      dial->setValueFromPoint(point);
    }
    return;
  }
  if (!focus.handleEvent(event) && event.type == KeyEnter)
    accept();
}
void AudioPicker::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport, {640, 800});
  const auto area = contentsRect().inset(Margins::uniform(14));
  const auto buttons = m_footer.metrics();
  const float width = util::min(area.width * .48f, util::max(132.f, buttons.width * 2 + buttons.spacing));
  const float x = area.right() - width;
  const float listWidth = x - area.x - 14;
  const float statusHeight = m_status->text().empty() ? 0.f : 30.f;
  m_list->setGeometry({area.x, area.y, listWidth, area.height - statusHeight});
  m_status->setGeometry({area.x, area.bottom() - statusHeight, listWidth, statusHeight});
  m_play->setGeometry({x, area.y, width * .5f - 3, 30});
  const float center = x + width / 2;
  m_stop->setGeometry({center + 3, area.y, width * .5f - 3, 30});
  const float step = util::max(0.f, (area.height - 82) / 3);
  const float diameter = util::max(0.f, util::min(width * .5f, step - 56));
  const float valueWidth = util::min(width, 96.f);
  for (size_t i = 0; i < m_dials.size(); ++i) {
    const float top = area.y + 38 + step * i + util::max(2.f, (step - diameter - 52) / 2);
    const float labelWidth = util::min(width, renderer.measureText(m_labels[i]->text()).width + 2);
    m_labels[i]->setGeometry({center - labelWidth / 2, top, labelWidth, 22});
    m_dials[i]->setGeometry({center - diameter / 2, top + 23, diameter, diameter});
    m_numbers[i]->setGeometry({center - valueWidth / 2, top + diameter + 25, valueWidth, 26});
  }
  m_footer.layout({x, area.bottom() - 34, width, 34}, m_buttons);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_audio != m_baseline);
  Dialog::render(renderer, theme);
  for (size_t i = 0; i <= m_dials.size(); ++i) {
    const float y = area.y + 38 + step * i;
    renderer.drawLine({x, y}, {area.right(), y}, theme.palette.border, 1.f);
  }
}
} // namespace editor
