#include "Editor/Graphics/AnimationAudio.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include "Editor/Project/Sound.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
constexpr std::size_t MAX_VOICES = 16;

int parameter(const Json& sound, const char* key, int defaultValue, int minimum, int maximum) {
  const auto value = sound.find(key);
  if (value == sound.end() || !value->is_number()) {
    return defaultValue;
  }

  const auto amount = value->get<double>();
  return std::isfinite(amount) ? static_cast<int>(std::clamp(amount, static_cast<double>(minimum), static_cast<double>(maximum))) : defaultValue;
}
} // namespace

void AnimationAudio::load(const std::filesystem::path& project, const Json& record) {
  stop();
  m_project = project;
  m_cues.clear();
  m_muted.clear();
  const bool cells = animationType(record) == AnimationType::Cells;
  const auto track = record.find(cells ? "timings" : "soundTimings");
  if (track == record.end() || !track->is_array()) {
    return;
  }

  for (std::size_t index = 0; index < track->size(); ++index) {
    const auto& entry = track->at(index);
    const auto frame = entry.find("frame");
    const auto sound = entry.find("se");
    if (frame == entry.end() || !frame->is_number_integer() || *frame < 0 || *frame > 999999 || sound == entry.end()) {
      continue;
    }

    const auto name = sound->find("name");
    if (name == sound->end() || !name->is_string() || !ResourceManager::validSoundName(name->get_ref<const std::string&>())) {
      continue;
    }

    m_cues.push_back({
        .frame = frame->get<int>(),
        .name = name->get<std::string>(),
        .volume = parameter(*sound, "volume", 90, 0, 100),
        .pitch = parameter(*sound, "pitch", 100, 50, 150),
        .pan = parameter(*sound, "pan", 0, -100, 100),
        .source = index,
    });
  }

  // Moving a key can put its JSON entry out of order. Keep simultaneous cues
  // in their authored order when a long render step crosses several frames.
  std::ranges::stable_sort(m_cues, {}, &Cue::frame);
}

void AnimationAudio::play(int first, int last) {
  if (m_project.empty() || first > last) {
    return;
  }

  auto cue = std::ranges::lower_bound(m_cues, first, {}, &Cue::frame);
  if (cue == m_cues.end() || cue->frame > last) {
    return;
  }

  std::erase_if(m_voices, [](const Voice& voice) {
    return !voice.sound.isPlaying();
  });

  for (; cue != m_cues.end() && cue->frame <= last; ++cue) {
    if (cue->volume == 0 || m_muted.contains(cue->source)) {
      continue;
    }

    if (!AudioDevice::initialize()) {
      return;
    }

    const auto buffer = ResourceManager::instance()->loadSE(m_project, cue->name);
    if (!buffer) {
      continue;
    }

    if (m_voices.size() >= MAX_VOICES) {
      m_voices.pop_front();
    }

    auto& sound = m_voices.emplace_back(cue->source, Sound(buffer)).sound;
    sound.setVolume(static_cast<float>(cue->volume));
    sound.setPitch(static_cast<float>(cue->pitch) / 100.F);
    sound.setPan(static_cast<float>(cue->pan) / 100.F);
    sound.play();
  }
}

void AnimationAudio::setMuted(const std::set<std::size_t>& sources) {
  m_muted = sources;
  std::erase_if(m_voices, [this](const Voice& voice) {
    return m_muted.contains(voice.source);
  });
}

void AnimationAudio::stop() {
  m_voices.clear();
}

bool AnimationAudio::playing() const {
  return std::ranges::any_of(m_voices, [](const Voice& voice) {
    return voice.sound.isPlaying();
  });
}

bool AnimationAudio::playing(std::size_t source) const {
  return std::ranges::any_of(m_voices, [source](const Voice& voice) {
    return voice.source == source && voice.sound.isPlaying();
  });
}
} // namespace editor
