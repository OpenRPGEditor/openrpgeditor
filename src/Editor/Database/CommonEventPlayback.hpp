#ifndef ORE_EDITOR_DATABASE_COMMON_EVENT_PLAYBACK_HPP
#define ORE_EDITOR_DATABASE_COMMON_EVENT_PLAYBACK_HPP

#include <cstdint>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace editor {
// The common-event picture preview is independent of the game interpreter.
// It owns a snapshot of the display commands and its own test inputs.
class CommonEventPlayback {
public:
  struct Frame {
    int row;
    int pictureId;
    std::string name;
  };

  [[nodiscard]] bool load(const nlohmann::ordered_json& list);
  void reset();
  void tick();
  [[nodiscard]] bool seek(int frame);

  [[nodiscard]] int current() const {
    return m_current;
  }

  [[nodiscard]] int skipped() const {
    return m_skipped;
  }

  [[nodiscard]] const std::vector<Frame>& frames() const {
    return m_frames;
  }

  [[nodiscard]] const std::map<int, bool>& switches() const {
    return m_switches;
  }

  [[nodiscard]] const std::map<int, int>& variables() const {
    return m_variables;
  }

  void setSwitch(int id, bool value);
  void setVariable(int id, int value);

private:
  enum class Kind : std::uint8_t {
    None,
    Show,
    Erase,
    Wait,
    Switch,
    Variable,
    Jump,
  };

  struct Step {
    Kind kind{Kind::None};
    int target{};
    int id{};
    int value{};
    int compare{};
    bool indirect{};
  };

  bool parse(const nlohmann::ordered_json& list);
  bool condition(Step& step, const nlohmann::ordered_json& args);
  [[nodiscard]] bool matches(const Step& step) const;

  std::vector<Step> m_steps;
  std::vector<Frame> m_frames;
  std::map<int, bool> m_switches;
  std::map<int, int> m_variables;
  int m_current{-1};
  int m_next{};
  int m_wait{};
  int m_skipped{};
};
} // namespace editor

#endif
