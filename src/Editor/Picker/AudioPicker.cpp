#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Picker/AudioPicker.ui.hpp"
#include "Editor/Picker/MediaInputPriv.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <algorithm>
#include <cmath>

namespace editor {
namespace {
constexpr std::array PARAMETERS{"volume", "pitch", "pan"};
constexpr const char* FOLDERS[] = {"bgm", "bgs", "me", "se"};
constexpr const char* TITLES[] = {trNoop("Select BGM"), trNoop("Select BGS"), trNoop("Select ME"), trNoop("Select SE")};
} // namespace

bool AudioPicker::loadForm() {
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*m_form, "AudioPicker");
  if (!form.load<glacier::generated::AUDIO_PICKER>()) {
    return false;
  }

  form.bind(m_list, "audioFiles");
  form.bind(m_controls, "controls");
  form.bind(m_play, "play");
  form.bind(m_stop, "stop");
  form.bind(m_status, "status");
  for (size_t i = 0; i < PARAMETERS.size(); ++i) {
    const std::string name(PARAMETERS[i]);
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
: glacier::Dialog("") {
  setOpen(false);
  setMovable(true);
  m_ready = loadForm();
  if (!m_ready) {
    return;
  }

  m_list->rowSelected.connect([this](int row) {
    if (!m_loading && row >= 0) {
      select(row);
    }
  });

  m_play->clicked.connect([this] {
    play();
  });

  m_stop->clicked.connect([this] {
    m_sound.stop();
  });

  for (size_t i = 0; i < PARAMETERS.size(); ++i) {
    m_defaults[i] = m_numbers[i]->value();
    m_numbers[i]->valueChanged.connect([this, i](int value) {
      if (!m_loading) {
        m_audio[PARAMETERS[i]] = value;
        adjust();
      }
    });
  }

  m_buttons[0]->clicked.connect([this] {
    accept();
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  finished.connect([this](glacier::DialogCode) {
    m_sound = Sound{};
    releaseDial();
  });

  m_translationChange = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

void AudioPicker::releaseDial() {
  if (auto* dial = std::exchange(m_drag, nullptr)) {
    dial->setPressed(false);
  }
}

void AudioPicker::open(AudioCategory category, const nlohmann::ordered_json& audio) {
  if (!m_ready) {
    return;
  }

  m_loading = true;
  releaseDial();
  m_category = category;
  m_audio = audio.is_object() ? audio : nlohmann::ordered_json::object();
  const auto name = m_audio.find("name");
  const auto current = name != m_audio.end() && name->is_string() ? name->get<std::string>() : std::string{};
  m_audio["name"] = current;
  m_directory.open(ResourceManager::instance()->audioPath(), FOLDERS[size_t(category)], current, MediaDirectory::Type::Audio);
  populate(true);
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    const auto* spin = m_numbers[i];
    const auto value = m_audio.find(PARAMETERS[i]);
    const int initial = value != m_audio.end() && value->is_number() ? int(std::clamp(value->get<double>(), double(spin->minimum()), double(spin->maximum()))) : m_defaults[i];
    m_numbers[i]->setValue(initial);
    if (value == m_audio.end()) {
      m_audio[PARAMETERS[i]] = initial;
    }
  }

  m_loading = false;
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_baseline = m_audio;
  setOpen(true);
  for (auto* item : glacier::FocusChain(*this).tabStops()) {
    item->setFocused(item == m_list);
  }
}

void AudioPicker::populate(bool initial) {
  const bool loading = std::exchange(m_loading, true);
  m_list->clear();
  m_list->addItem(glacier::tr("(None)"));
  const auto& current = m_audio["name"].get_ref<const std::string&>();
  int selected = current.empty() ? 0 : -1;
  for (const auto& item : m_directory.entries()) {
    if (item.folder) {
      m_directory.addFolder(*m_list, item.label);
    } else {
      if (item.key == current) {
        selected = m_list->count();
      }

      m_list->addItem(item.label);
    }
  }

  if (initial && selected < 0) {
    selected = m_list->count();
    m_list->addItem(current);
  }

  m_list->setCurrentRow(selected);
  if (initial) {
    select(selected);
  }

  m_loading = loading;
}

bool AudioPicker::navigate(bool up) {
  const int row = m_list->currentRow();
  const auto& entries = m_directory.entries();
  if (!up && (row <= 0 || row > int(entries.size()) || !entries[row - 1].folder)) {
    return false;
  }

  if (m_directory.enter(up ? ".." : entries[row - 1].label)) {
    populate(false);
  }

  return true;
}

void AudioPicker::select(int row) {
  const auto& entries = m_directory.entries();
  const auto* item = row > 0 && row <= int(entries.size()) ? &entries[row - 1] : nullptr;
  if (item && item->folder) {
    return;
  }

  m_sound = Sound{};
  m_failed = false;
  m_audio["name"] = item ? item->key : row ? std::string(m_list->currentText()) : std::string{};
  m_selectedFile = item ? item->path : std::filesystem::path{};
  m_play->setEnabled(m_directory.available(m_selectedFile));
  translate();
}

void AudioPicker::translate() {
  setTitle(glacier::tr(TITLES[size_t(m_category)]));
  if (m_list->count()) {
    m_list->setCellText(0, 0, glacier::tr("(None)"));
  }

  m_status->setText(m_failed ? glacier::tr("Unable to play audio.") : m_audio.contains("name") && m_audio["name"] != "" && !m_play->isEnabled() ? glacier::tr("Audio file not found.") : "");
  m_status->setVisible(!m_status->text().empty());
}

void AudioPicker::adjust() {
  m_sound.setVolume(float(m_numbers[0]->value()));
  m_sound.setPitch(m_numbers[1]->value() / 100.f);
  m_sound.setPan(m_numbers[2]->value() / 100.f);
}

void AudioPicker::play() {
  if (!m_play->isEnabled()) {
    return;
  }

  if (!m_directory.available(m_selectedFile)) {
    return;
  }

  if (!AudioDevice::initialize()) {
    m_failed = true;
    translate();
    return;
  }

  m_sound = Sound(ResourceManager::instance()->loadSound(m_selectedFile));
  adjust();
  m_sound.play();
  m_failed = !m_sound.isPlaying();
  translate();
}

void AudioPicker::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  using enum glacier::render::InputEventType;
  if (handleMediaButton(*m_form, event, {m_play, m_stop, m_buttons.at(0), m_buttons.at(1)})) {
    return;
  }

  if (m_list->isFocused()) {
    if (event.type == KeyBackspace || event.type == KeyLeft) {
      navigate(true);
      return;
    }

    if ((event.type == KeyEnter || event.type == KeyRight) && navigate(false)) {
      return;
    }
  }

  if (handleMove(event, viewport) || handleViewScrollBars(event, {m_list})) {
    return;
  }

  if (event.type == MouseUp || event.type == FocusLost || (event.type == MouseMove && event.leftButtonHeld == false)) {
    releaseDial();
  }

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

  glacier::FocusChain focus(*this);
  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
    if (m_drag) {
      m_drag->setValueFromPoint(point);
      return;
    }

    m_list->handleMouseMove(point);
    for (auto* spin : m_numbers) {
      spin->handleMouseMove(point);
    }

    for (auto* item : focus.tabStops()) {
      item->setHovered(item->geometry().contains(point));
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    auto* item = focus.current();
    if (!item || !item->geometry().contains(point)) {
      return;
    }

    if (item == m_list) {
      if (m_list->handleClick(point) && event.clicks >= 2 && !navigate(false)) {
        play();
      }
    } else if (auto* spin = dynamic_cast<glacier::SpinBox*>(item)) {
      spin->handleClick(point);
    } else if (auto* dial = dynamic_cast<glacier::Dial*>(item)) {
      releaseDial();
      m_drag = dial;
      dial->setPressed(true);
      dial->setValueFromPoint(point);
    }

    return;
  }

  if (focus.handleEvent(event)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
  } else if (event.type == KeyEnter) {
    accept();
  }
}

void AudioPicker::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto viewport = renderer.currentClipRect();
  layoutIn(viewport, {640, 800});
  const auto area = contentsRect().inset(glacier::Margins::uniform(14));
  const auto buttons = m_footer.metrics();
  m_controls->setFixedWidth(glacier::util::min(area.width * .48f, glacier::util::max(132.f, buttons.width * 2 + buttons.spacing)));
  m_directory.tintFolders(*m_list, theme.palette.textPrimary);
  m_form->setGeometry(area);
  m_footer.layout(m_footerRow->geometry(), m_buttons);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_audio != m_baseline);
  glacier::Dialog::render(renderer, theme);
  const auto column = m_controls->geometry();
  for (const auto* row : {m_groups[0], m_groups[1], m_groups[2], m_footerRow}) {
    const float y = row->geometry().y - 6.5f;
    renderer.drawLine({column.x, y}, {column.right(), y}, theme.palette.border, 1.f);
  }
}
} // namespace editor
