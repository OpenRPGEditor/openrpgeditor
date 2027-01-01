#ifndef RPGM_EVENT_COMMAND_DRAFT_HPP
#define RPGM_EVENT_COMMAND_DRAFT_HPP

#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string>

struct ControlVariables;
class IEventCommand;

namespace rpgm {
class EventCommandDraft final {
  using Json = nlohmann::ordered_json;

public:
  // MZ appends Last after the shared MV game data categories.
  static constexpr int LAST_CATEGORY = magic_enum::enum_integer(GameDataType::Last);

  [[nodiscard]] Json& record() {
    return m_record;
  }

  [[nodiscard]] const Json& record() const {
    return m_record;
  }

  [[nodiscard]] Json& parameters();
  [[nodiscard]] const Json& parameters() const;
  [[nodiscard]] bool hasValidParameters(int maxId) const;
  [[nodiscard]] bool validRandomRange() const;
  void setTimer(TimerControl control, int minutes, int seconds);
  [[nodiscard]] bool setControlRange(int first, int last);
  void setVariableOperand(const ControlVariables& command);
  void setSwitch(ValueControl value);
  void update(const IEventCommand& command);

  void open(const Json& record);
  [[nodiscard]] bool select(int code, bool mz);
  [[nodiscard]] bool modified() const;
  [[nodiscard]] static std::string caption(int code);
  [[nodiscard]] static bool hasSettings(int code);
  [[nodiscard]] static bool immediate(int code);

  [[nodiscard]] int code() const {
    return m_code;
  }

  [[nodiscard]] EventCode type() const {
    return static_cast<EventCode>(m_code);
  }

  [[nodiscard]] bool hasDraft(int code) const {
    return m_drafts.contains(code);
  }

  [[nodiscard]] bool picking() const {
    return m_picking;
  }

private:
  Json m_record;
  Json m_original;
  std::map<int, Json> m_drafts;
  int m_code{};
  bool m_picking{};
};
} // namespace rpgm

#endif
