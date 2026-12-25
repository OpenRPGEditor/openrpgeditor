#pragma once

#include <filesystem>
#include <memory>

namespace AudioDevice {
/**
 * Opens the default playback device. Sounds can't be loaded or played before this, or after shutdown().
 */
bool initialize();
void shutdown();
} // namespace AudioDevice

/**
 * Decoded audio, shared between the sounds playing it.
 */
class SoundBuffer {
public:
  SoundBuffer() = default;
  explicit SoundBuffer(const std::filesystem::path& path);

  explicit operator bool() const;

  [[nodiscard]] bool isShared() const noexcept {
    return m_audio.use_count() > 1;
  }

  [[nodiscard]] bool operator==(const SoundBuffer&) const noexcept = default;

  [[nodiscard]] int channels() const {
    return m_channels;
  }

private:
  friend class Sound;
  struct Audio;
  std::shared_ptr<Audio> m_audio;
  int m_channels{0};
};

/**
 * Plays a SoundBuffer with RPG Maker's volume, pitch and pan semantics.
 */
class Sound {
public:
  Sound();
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

  [[nodiscard]] float volume() const {
    return m_volume;
  }

  /**
   * Playback rate, so 1 is normal and 0.5 is an octave lower and half the speed, like RPG Maker's pitch / 100.
   */
  void setPitch(float pitch);

  [[nodiscard]] float pitch() const {
    return m_pitch;
  }

  /**
   * -1 is fully left and 1 fully right.
   */
  void setPan(float pan);
  [[nodiscard]] float pan() const;

private:
  struct Playback;
  std::unique_ptr<Playback> m_playback;
  float m_volume{100.f};
  float m_pitch{1.f};
};
