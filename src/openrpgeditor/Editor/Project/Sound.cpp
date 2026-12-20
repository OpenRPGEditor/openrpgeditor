#include "Editor/Project/Sound.hpp"

#include "Editor/Logging/Log.hpp"

#include <SDL3_mixer/SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace {
MIX_Mixer* g_mixer = nullptr;

/**
 * RPG Maker MV pans with a WebAudio PannerNode in equal power mode, placed at (pan, 0, 1 - |pan|) relative to the
 * listener (WebAudio._updatePanner in rpg_core.js). This is the azimuth, in degrees, that the node works out from that
 * position: 0 straight ahead, -90 fully left and 90 fully right.
 */
float panAzimuth(const float pan) {
  const float amount = std::abs(std::clamp(pan, -1.f, 1.f));
  return std::copysign(std::atan2(amount, 1.f - amount) * 180.f / std::numbers::pi_v<float>, pan);
}
} // namespace

namespace AudioDevice {
bool initialize() {
  if (!MIX_Init()) {
    APP_ERROR("Failed to initialize SDL_mixer: {}", SDL_GetError());
    return false;
  }

  // Panning works on a pair of channels, so ask for stereo and let SDL map it to whatever the device has
  constexpr SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
  g_mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
  if (!g_mixer) {
    APP_ERROR("Failed to open the audio device: {}", SDL_GetError());
    MIX_Quit();
    return false;
  }
  return true;
}

void shutdown() {
  // This destroys every mixer, track and audio, anything still holding one finds the mixer gone and leaves it be
  g_mixer = nullptr;
  MIX_Quit();
}

MIX_Mixer* mixer() { return g_mixer; }
} // namespace AudioDevice

SoundBuffer::SoundBuffer(const std::filesystem::path& path) {
  if (!AudioDevice::mixer()) {
    return;
  }

  // Not predecoded, BGM can be several minutes long and would hold up the UI while it decodes
  MIX_Audio* audio = MIX_LoadAudio(AudioDevice::mixer(), path.generic_string().c_str(), false);
  if (!audio) {
    APP_ERROR("Failed to load '{}': {}", path.generic_string(), SDL_GetError());
    return;
  }

  SDL_AudioSpec spec{};
  MIX_GetAudioFormat(audio, &spec);
  m_channels = spec.channels;
  m_audio = std::shared_ptr<MIX_Audio>(audio, [](MIX_Audio* audio) {
    if (AudioDevice::mixer()) {
      MIX_DestroyAudio(audio);
    }
  });
}

Sound::Sound(const SoundBuffer& buffer)
: m_buffer(buffer)
, m_state(std::make_unique<PanState>()) {
  if (!m_buffer || !AudioDevice::mixer()) {
    return;
  }

  m_track = MIX_CreateTrack(AudioDevice::mixer());
  if (!m_track) {
    APP_ERROR("Failed to create an audio track: {}", SDL_GetError());
    return;
  }
  MIX_SetTrackAudio(m_track, m_buffer.m_audio.get());
  m_state->monoSource = m_buffer.channels() == 1;
  MIX_SetTrackCookedCallback(m_track, applyPan, m_state.get());
}

Sound::~Sound() {
  if (m_track && AudioDevice::mixer()) {
    MIX_DestroyTrack(m_track);
  }
}

Sound::Sound(Sound&& other) noexcept
: m_buffer(std::move(other.m_buffer))
, m_track(std::exchange(other.m_track, nullptr))
, m_state(std::move(other.m_state))
, m_volume(other.m_volume)
, m_pitch(other.m_pitch) {}

Sound& Sound::operator=(Sound&& other) noexcept {
  std::swap(m_buffer, other.m_buffer);
  std::swap(m_track, other.m_track);
  std::swap(m_state, other.m_state);
  std::swap(m_volume, other.m_volume);
  std::swap(m_pitch, other.m_pitch);
  return *this;
}

void Sound::play() {
  if (m_track) {
    MIX_PlayTrack(m_track, 0);
  }
}

void Sound::stop() {
  if (m_track) {
    MIX_StopTrack(m_track, 0);
  }
}

bool Sound::isPlaying() const { return m_track && MIX_TrackPlaying(m_track); }

void Sound::setVolume(const float volume) {
  m_volume = std::clamp(volume, 0.f, 100.f);
  if (m_track) {
    MIX_SetTrackGain(m_track, m_volume / 100.f);
  }
}

void Sound::setPitch(const float pitch) {
  // The range SDL_mixer accepts
  m_pitch = std::clamp(pitch, 0.01f, 100.f);
  if (m_track) {
    MIX_SetTrackFrequencyRatio(m_track, m_pitch);
  }
}

void Sound::setPan(const float pan) {
  if (m_state) {
    m_state->pan = std::clamp(pan, -1.f, 1.f);
  }
}

// Equal power panning as WebAudio specifies it: https://www.w3.org/TR/webaudio/#Spatialization-equal-power-panning
void SDLCALL Sound::applyPan(void* userdata, MIX_Track* /*track*/, const SDL_AudioSpec* spec, float* pcm, const int samples) {
  const auto* state = static_cast<const PanState*>(userdata);
  const int channels = spec->channels;
  if (channels < 2) {
    return;
  }

  const float azimuth = panAzimuth(state->pan);
  if (state->monoSource) {
    // Mono sources reach us with the same signal on both sides
    const float x = (azimuth + 90.f) / 180.f;
    const float leftGain = std::cos(x * std::numbers::pi_v<float> / 2);
    const float rightGain = std::sin(x * std::numbers::pi_v<float> / 2);
    for (int i = 0; i + 1 < samples; i += channels) {
      const float input = pcm[i];
      pcm[i] = input * leftGain;
      pcm[i + 1] = input * rightGain;
    }
    return;
  }

  // Centered stereo passes through untouched
  if (azimuth == 0.f) {
    return;
  }

  // Stereo is panned by moving the far side's signal into the near side
  const float x = azimuth <= 0.f ? (azimuth + 90.f) / 90.f : azimuth / 90.f;
  const float leftGain = std::cos(x * std::numbers::pi_v<float> / 2);
  const float rightGain = std::sin(x * std::numbers::pi_v<float> / 2);
  for (int i = 0; i + 1 < samples; i += channels) {
    const float left = pcm[i];
    const float right = pcm[i + 1];
    if (azimuth <= 0.f) {
      pcm[i] = left + right * leftGain;
      pcm[i + 1] = right * rightGain;
    } else {
      pcm[i] = left * leftGain;
      pcm[i + 1] = right + left * rightGain;
    }
  }
}
