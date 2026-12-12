#pragma once
#include "Database/Audio.hpp"
#include "Database/Database.hpp"
#include "Editor/Project/Directory.hpp"
#include "Editor/Project/Sound.hpp"

#include <iostream>

/**
 * @name SoundPicker
 * Provides a common UI tool to select a sound file
 */
namespace fs = std::filesystem;
class SoundPicker {
public:
  SoundPicker() = default;

  [[nodiscard]] Audio& selectedAudio() { return m_audio; }

  /**
   * Draws the SoundPicker elements.
   * @return True if any of the values were modified, false otherwise
   */
  bool draw();
  void show(SEType type) {
    m_audios = m_audioDir.value().getDirectoryContents();
    m_folders = m_audioDir.value().getDirectories();
    m_type = type;
    m_open = true;
    m_audioDir.emplace("audio/se", ".ogg", m_audio.name());
  };

private:
  Audio m_audio;
  std::vector<std::string> m_audios;
  int m_selected{0};
  bool m_toneInvalid{true};
  bool m_modified{false};
  bool m_open{false};

  SEType m_type;

  Sound m_sound;

  int m_selectedFolder{-1};
  std::optional<Directory> m_audioDir;
  std::vector<std::string> m_folders;

  bool playAudio(const std::string& path) {
    const SoundBuffer buffer((Database::instance()->basePath / path).replace_extension(m_audioDir->getExt()));
    if (!buffer) {
      return false;
    }

    // Keep whatever was set up for the previous sound
    const float volume = m_sound.volume();
    const float pitch = m_sound.pitch();
    const float pan = m_sound.pan();
    m_sound = Sound(buffer);
    m_sound.setVolume(volume);
    m_sound.setPitch(pitch);
    m_sound.setPan(pan);
    m_sound.play();
    return true;
  }
  void setVolume(int volume) {
    m_sound.setVolume(volume); // 0% to 100%
  }
  void setPanning(int value) { m_sound.setPan(static_cast<float>(value) / 100.f); }
  void setPitch(int value) { m_sound.setPitch(value / 100.f); }
  void stopAudio() { m_sound.stop(); }
};
