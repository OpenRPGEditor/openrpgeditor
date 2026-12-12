#pragma once

#include <SDL3/SDL_audio.h>

#include <atomic>
#include <filesystem>
#include <memory>

struct MIX_Audio;
struct MIX_Mixer;
struct MIX_Track;

namespace AudioDevice {
/**
 * Opens the default playback device. Sounds can't be loaded or played before this, or after shutdown().
 */
bool initialize();
void shutdown();
[[nodiscard]] MIX_Mixer* mixer();
} // namespace AudioDevice

/**
 * Decoded audio, shared between the sounds playing it.
 */
class SoundBuffer {
public:
  SoundBuffer() = default;
  explicit SoundBuffer(const std::filesystem::path& path);

  explicit operator bool() const { return m_audio != nullptr; }
  [[nodiscard]] int channels() const { return m_channels; }

private:
  friend class Sound;
  std::shared_ptr<MIX_Audio> m_audio;
  int m_channels{0};
};

/**
 * Plays a SoundBuffer with RPG Maker's volume, pitch and pan semantics.
 */
class Sound {
public:
  Sound() = default;
  explicit Sound(const SoundBuffer& buffer);
  ~Sound();

  Sound(Sound&& other) noexcept;
  Sound& operator=(Sound&& other) noexcept;
  Sound(const Sound&) = delete;
  Sound& operator=(const Sound&) = delete;

  void play();
  void stop();
  [[nodiscard]] bool isPlaying() const;

  /**
   * 0 to 100, like RPG Maker.
   */
  void setVolume(float volume);
  [[nodiscard]] float volume() const { return m_volume; }

  /**
   * Playback rate, so 1 is normal and 0.5 is an octave lower and half the speed, like RPG Maker's pitch / 100.
   */
  void setPitch(float pitch);
  [[nodiscard]] float pitch() const { return m_pitch; }

  /**
   * -1 is fully left and 1 fully right.
   */
  void setPan(float pan);
  [[nodiscard]] float pan() const { return m_state ? m_state->pan.load() : 0.f; }

private:
  // Read on the audio thread while the sound is mixed, so it lives somewhere that doesn't move with the Sound
  struct PanState {
    std::atomic<float> pan{0.f};
    bool monoSource{false};
  };

  static void SDLCALL applyPan(void* userdata, MIX_Track* track, const SDL_AudioSpec* spec, float* pcm, int samples);

  SoundBuffer m_buffer;
  MIX_Track* m_track{nullptr};
  std::unique_ptr<PanState> m_state;
  float m_volume{100.f};
  float m_pitch{1.f};
};
