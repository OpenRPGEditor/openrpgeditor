#include "Database/Event.hpp"
#include "Database/Map.hpp"

#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>

namespace {
using Json = nlohmann::ordered_json;

bool emptyEvents(const Map& map) {
  const Json saved = map;
  return map.events().empty() && saved.contains("events") && saved.at("events") == Json::array();
}

bool checkInsertion() {
  Map map;
  Event event;
  event.setId(3);
  event.setName("EV003 ");
  event.markSaved();
  if (map.createEventFromTemplate(event) == nullptr || map.events().size() != 4 || map.events().at(2) || !map.isModified()) {
    return false;
  }

  event.setId(2);
  event.setName("LEVEL");
  if (map.createEventFromTemplate(event) == nullptr || map.events().size() != 4) {
    return false;
  }

  map.markSaved();
  const Json original = map;
  event.setName("Door");
  const auto* inserted = map.createEventFromTemplate(event);
  const auto& slots = map.events();
  if (inserted == nullptr || inserted->name() != "Door" || slots.size() != 5 || slots.at(1)) {
    return false;
  }

  const auto& custom = slots.at(3);
  const auto& generated = slots.at(4);
  if (!custom || custom->id() != 3 || custom->name() != "LEVEL" || !generated || generated->id() != 4 || generated->name() != "EV004") {
    std::println(stderr, "Displaced event names or IDs changed incorrectly.");
    return false;
  }

  map.restoreOriginal();
  return Json(map) == original && !map.isModified();
}

bool checkAliasedTemplate() {
  Map map;
  const Json initial = {{"events", Json::array({nullptr, Json{{"id", 1}, {"name", "EV001"}}, nullptr, Json{{"id", 3}, {"name", "EV014"}}})}};
  initial.get_to(map);
  const auto& source = map.events().at(1);
  if (!source) {
    return false;
  }

  const auto* inserted = map.createEventFromTemplate(*source);
  const auto& slots = map.events();
  if (inserted == nullptr || inserted->name() != "EV001" || slots.size() != 5 || slots.at(3)) {
    return false;
  }

  const auto& generated = slots.at(2);
  const auto& custom = slots.at(4);
  return generated && generated->name() == "EV002" && custom && custom->id() == 4 && custom->name() == "EV014";
}

bool checkReservedSlot() {
  Map map;
  Event event;
  for (const int slot : {-1, 0, std::numeric_limits<int>::max()}) {
    event.setId(slot);
    if (map.createEventFromTemplate(event) != nullptr || !map.events().empty() || map.isModified()) {
      return false;
    }
  }

  return true;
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
  return checkEvents() && checkInsertion() && checkAliasedTemplate() && checkReservedSlot() ? 0 : 1;
}
