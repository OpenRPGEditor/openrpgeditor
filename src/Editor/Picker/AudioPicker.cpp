#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Picker/AudioPicker.ui.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
namespace editor {
using namespace glacier;
namespace {
namespace fs = std::filesystem;
constexpr std::array parameters{"volume", "pitch", "pan"};
constexpr const char* folders[] = {"bgm", "bgs", "me", "se"};
constexpr const char* titles[] = {trNoop("Select BGM"), trNoop("Select BGS"), trNoop("Select ME"), trNoop("Select SE")};
} // namespace

bool AudioPicker::loadForm() {
  m_form = emplaceChild<JsonLayout>();
  FormBindings form(*m_form, "AudioPicker");
  if (!form.load<generated::AudioPicker>())
    return false;
  form.bind(m_list, "audioFiles");
  form.bind(m_controls, "controls");
  form.bind(m_play, "play");
  form.bind(m_stop, "stop");
  form.bind(m_status, "status");
  for (size_t i = 0; i < parameters.size(); ++i) {
    const std::string name(parameters[i]);
    form.bind(m_groups[i], name + "Group");
    form.bind(m_dials[i], name + "Dial");
    form.bind(m_numbers[i], name);
  }
  form.bind(m_footerRow, "footer");
  form.bind(m_buttons[0], "ok");
  form.bind(m_buttons[1], "cancel");
  return form.valid();
}

AudioPicker::AudioPicker()
: Dialog("") {
  setOpen(false);
  setMovable(true);
  m_ready = loadForm();
  if (!m_ready)
    return;
  m_list->rowSelected.connect([this](int row) {
    if (!m_loading && row >= 0)
      select(row);
  });
  m_play->clicked.connect([this] { play(); });
  m_stop->clicked.connect([this] { m_sound.stop(); });
  for (size_t i = 0; i < parameters.size(); ++i) {
    m_defaults[i] = m_numbers[i]->value();
    m_numbers[i]->valueChanged.connect([this, i](int value) {
      if (!m_loading) {
        m_audio[parameters[i]] = value;
        adjust();
      }
    });
  }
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
  if (!m_ready)
    return;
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
    const auto* spin = m_numbers[i];
    const auto value = m_audio.find(parameters[i]);
    const int initial = value != m_audio.end() && value->is_number() ? int(std::clamp(value->get<double>(), double(spin->minimum()), double(spin->maximum()))) : m_defaults[i];
    m_numbers[i]->setValue(initial);
    if (value == m_audio.end())
      m_audio[parameters[i]] = initial;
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
  m_status->setText(m_failed ? tr("Unable to play audio.") : m_list->currentRow() > 0 && !m_play->isEnabled() ? tr("Audio file not found.") : "");
  m_status->setVisible(!m_status->text().empty());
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
  m_controls->setFixedWidth(util::min(area.width * .48f, util::max(132.f, buttons.width * 2 + buttons.spacing)));
  m_form->setGeometry(area);
  m_footer.layout(m_footerRow->geometry(), m_buttons);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_audio != m_baseline);
  Dialog::render(renderer, theme);
  const auto column = m_controls->geometry();
  for (const auto* row : {m_groups[0], m_groups[1], m_groups[2], m_footerRow}) {
    const float y = row->geometry().y - 6.5f;
    renderer.drawLine({column.x, y}, {column.right(), y}, theme.palette.border, 1.f);
  }
}
} // namespace editor
