#include "Database/Event.hpp"
#include "Database/Map.hpp"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace {
using Json = nlohmann::ordered_json;

bool emptyEvents(const Map& map) {
  const Json saved = map;
  return map.events().empty() && saved.contains("events") && saved.at("events") == Json::array();
}

bool checkEvents() {
  Map map;
  const Json populated = {{"events", Json::array({nullptr, nullptr, Json{{"id", 2}, {"name", "Second"}}})}};
  populated.get_to(map);
  const Json saved = map;
  const auto& events = saved.at("events");
  if (events.size() != 3 || !events.at(0).is_null() || !events.at(1).is_null() || events.at(2).at("id") != 2 || events.at(2).at("name") != "Second") {
    return false;
  }

  Json::object().get_to(map);
  if (!emptyEvents(map)) {
    return false;
  }

  const auto* first = map.createNewEvent();
  if (first == nullptr || first->id() != 1 || map.events().size() != 2 || map.events().front().has_value()) {
    return false;
  }

  const Json empty = {{"events", Json::array()}};
  empty.get_to(map);
  return emptyEvents(map);
}
} // namespace

int main() {
  return checkEvents() ? 0 : 1;
}
