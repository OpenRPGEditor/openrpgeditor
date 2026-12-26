#ifndef ORE_ANIMATION_AUDIO_HPP
#define ORE_ANIMATION_AUDIO_HPP

#include "Editor/Project/Sound.hpp"

#include <cstddef>
#include <deque>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <set>
#include <string>
#include <vector>

namespace editor {
// Timings in the project use a 15 Hz clock for MV cells and 60 Hz for MZ effects.
// The player supplies inclusive, newly crossed frame ranges in that clock.
class AnimationAudio {
public:
  struct Cue {
    int frame;
    std::string name;
    int volume;
    int pitch;
    int pan;
    std::size_t source;
  };

  void load(const std::filesystem::path& project, const nlohmann::ordered_json& record);
  void play(int first, int last);
  void setMuted(const std::set<std::size_t>& sources);
  void stop();
  [[nodiscard]] bool playing() const;
  [[nodiscard]] bool playing(std::size_t source) const;

  [[nodiscard]] const std::vector<Cue>& cues() const {
    return m_cues;
  }

  [[nodiscard]] int lastFrame() const {
    return m_cues.empty() ? 0 : m_cues.back().frame;
  }

private:
  struct Voice {
    std::size_t source;
    Sound sound;
  };

  std::filesystem::path m_project;
  std::vector<Cue> m_cues;
  std::set<std::size_t> m_muted;
  std::deque<Voice> m_voices;
};
} // namespace editor

#endif
