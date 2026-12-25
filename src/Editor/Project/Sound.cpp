#include "Editor/Project/Sound.hpp"

#include "Editor/Logging/Log.hpp"

#include <SDL3/SDL_init.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>

namespace {
MIX_Mixer* g_mixer = nullptr;
// A device can be reopened at the same address. Handles from a previous session stay invalid.
std::uint64_t g_session = 0;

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
  if (g_mixer) {
    return true;
  }

  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    APP_ERROR("Failed to initialize audio: {}", SDL_GetError());
    return false;
  }

  if (!MIX_Init()) {
    APP_ERROR("Failed to initialize SDL_mixer: {}", SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return false;
  }

  // Panning works on a pair of channels, so ask for stereo and let SDL map it to whatever the device has
  constexpr SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
  g_mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
  if (!g_mixer) {
    APP_ERROR("Failed to open the audio device: {}", SDL_GetError());
    MIX_Quit();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return false;
  }

  ++g_session;
  return true;
}

void shutdown() {
  if (!g_mixer) {
    return;
  }

  MIX_DestroyMixer(g_mixer);
  g_mixer = nullptr;
  MIX_Quit();
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

} // namespace AudioDevice

struct SoundBuffer::Audio {
  MIX_Audio* handle{};
  std::uint64_t session{g_session};

  ~Audio() {
    if (handle && g_mixer && session == g_session) {
      MIX_DestroyAudio(handle);
    }
  }
};

SoundBuffer::operator bool() const {
  return g_mixer && m_audio && m_audio->session == g_session;
}

SoundBuffer::SoundBuffer(const std::filesystem::path& path) {
  if (!g_mixer) {
    return;
  }

  // Stream long BGM files instead of decoding them on the UI thread.
  auto* handle = MIX_LoadAudio(g_mixer, path.generic_string().c_str(), false);
  if (!handle) {
    APP_ERROR("Failed to load '{}': {}", path.generic_string(), SDL_GetError());
    return;
  }

  m_audio = std::make_shared<Audio>();
  m_audio->handle = handle;
  SDL_AudioSpec spec{};
  MIX_GetAudioFormat(handle, &spec);
  m_channels = spec.channels;
}

// The callback needs a stable address even when the owning Sound moves.
struct Sound::Playback {
  SoundBuffer buffer;
  MIX_Track* track{};
  std::atomic<float> pan{0.f};
  bool monoSource{false};

  ~Playback() {
    if (track && buffer) {
      MIX_DestroyTrack(track);
    }
  }

  static void SDLCALL applyPan(void* userdata, MIX_Track*, const SDL_AudioSpec* spec, float* pcm, int samples);
};

Sound::Sound() = default;

Sound::Sound(const SoundBuffer& buffer) {
  if (!buffer) {
    return;
  }

  auto playback = std::make_unique<Playback>();
  playback->buffer = buffer;
  playback->monoSource = buffer.channels() == 1;
  playback->track = MIX_CreateTrack(g_mixer);
  if (!playback->track || !MIX_SetTrackAudio(playback->track, buffer.m_audio->handle) || !MIX_SetTrackCookedCallback(playback->track, Playback::applyPan, playback.get())) {
    APP_ERROR("Failed to configure an audio track: {}", SDL_GetError());
    return;
  }

  m_playback = std::move(playback);
}

Sound::~Sound() = default;
Sound::Sound(Sound&&) noexcept = default;
Sound& Sound::operator=(Sound&&) noexcept = default;

void Sound::play() {
  if (m_playback && m_playback->buffer) {
    MIX_PlayTrack(m_playback->track, 0);
  }
}

void Sound::stop() {
  if (m_playback && m_playback->buffer) {
    MIX_StopTrack(m_playback->track, 0);
  }
}

bool Sound::isPlaying() const {
  return m_playback && m_playback->buffer && MIX_TrackPlaying(m_playback->track);
}

void Sound::setVolume(const float volume) {
  m_volume = std::clamp(volume, 0.f, 100.f);
  if (m_playback && m_playback->buffer) {
    MIX_SetTrackGain(m_playback->track, m_volume / 100.f);
  }
}

void Sound::setPitch(const float pitch) {
  m_pitch = std::clamp(pitch, 0.01f, 100.f);
  if (m_playback && m_playback->buffer) {
    MIX_SetTrackFrequencyRatio(m_playback->track, m_pitch);
  }
}

void Sound::setPan(const float pan) {
  if (m_playback) {
    m_playback->pan = std::clamp(pan, -1.f, 1.f);
  }
}

float Sound::pan() const {
  return m_playback ? m_playback->pan.load() : 0.f;
}

// Equal power panning as WebAudio specifies it: https://www.w3.org/TR/webaudio/#Spatialization-equal-power-panning
void SDLCALL Sound::Playback::applyPan(void* userdata, MIX_Track* /*track*/, const SDL_AudioSpec* spec, float* pcm, const int samples) {
  const auto* state = static_cast<const Playback*>(userdata);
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
