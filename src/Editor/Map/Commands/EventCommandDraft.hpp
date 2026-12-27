#ifndef ORE_EVENT_COMMAND_DRAFT_HPP
#define ORE_EVENT_COMMAND_DRAFT_HPP

#include "Database/EventCode.hpp"
#include <functional>
#include <map>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace editor {
class EventCommandDraft final {
  using Json = nlohmann::ordered_json;

public:
  explicit EventCommandDraft(Json& record)
  : m_record(record) {}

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
  std::reference_wrapper<Json> m_record;
  Json m_original;
  std::map<int, Json> m_drafts;
  int m_code{};
  bool m_picking{};
};
} // namespace editor

#endif
