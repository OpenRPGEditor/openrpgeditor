#include "Database/Event.hpp"
#include "Database/EventCode.hpp"
#include "Database/Globals.hpp"
#include "Database/Map.hpp"
#include "Database/MapEventLinks.hpp"
#include "Database/MapEventTemplate.hpp"
#include <magic_enum/magic_enum.hpp>
#include <utility>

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

bool checkTemplateReferences() {
  const auto page = [](EventCode code, Json parameters) {
    const Json command{{"code", magic_enum::enum_integer(code)}, {"indent", 0}, {"parameters", std::move(parameters)}};
    return Json{{"list", Json::array({command})}};
  };

  const auto exchange = page(EventCode::Set_Event_Location, {2, magic_enum::enum_integer(TransferMode::Exchange_With_Another_Event), 3, 0, magic_enum::enum_integer(Direction::Retain)});
  const Json observer{{"id", 1}, {"pages", Json::array({exchange})}};
  const Json custom{{"id", 2}, {"name", "LEVEL"}};
  const Json automatic{{"id", 3}, {"name", "EV003"}};
  const Json records = Json::array({nullptr, observer, custom, automatic});
  const auto original = records.dump();
  const auto script = page(EventCode::Script, {"custom()"});
  const auto self = page(EventCode::Show_Animation, {3, 1, false});
  const auto missing = page(EventCode::Show_Animation, {4, 1, false});
  const Json event{{"id", 3}, {"pages", Json::array({self, script, missing})}, {"plugin", "retained"}};
  rpgm::mapData::TemplatePlacement placement{.mapId = 7, .width = 3, .height = 2, .slot = 2, .column = 2, .row = 1, .direction = Direction::Up, .limit = 3};
  if (placement.prepare(records, event)) {
    return false;
  }

  placement.limit = 4;
  const auto change = placement.prepare(records, event);
  if (!change || records.dump() != original || change->size != 5 || change->related.size() != 3 || change->issues.size() != 2) {
    return false;
  }

  const auto& edits = change->related;
  const auto& params = edits.at(0).record.at("pages").front().at("list").front().at("parameters");
  if (edits.at(0).id != 1 || params.at(0) != 3 || params.at(2) != 4 || edits.at(1).id != 3 || edits.at(1).record.at("name") != "LEVEL" || edits.at(2).id != 4 ||
      edits.at(2).record.at("name") != "EV004") {
    return false;
  }

  const auto& inserted = change->inserted;
  const auto& pages = inserted.at("pages");
  for (const auto& item : pages) {
    if (item.at("image").at("direction") != magic_enum::enum_integer(Direction::Up)) {
      return false;
    }
  }

  using Reason = rpgm::MapEventLinks::Reason;
  return inserted.at("plugin") == "retained" && inserted.at("id") == 2 && inserted.at("x") == 2 && inserted.at("y") == 1 && pages.front().at("list").front().at("parameters").front() == 2 &&
         pages.at(1).at("list") == script.at("list") && pages.back().at("list").front().at("parameters").front() == 5 && change->issues.front().page == 2 &&
         change->issues.front().reason == Reason::CustomCommand && change->issues.back().page == 3 && change->issues.back().reason == Reason::MissingTarget;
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
  return checkTemplateReferences() && checkEvents() && checkInsertion() && checkAliasedTemplate() && checkReservedSlot() ? 0 : 1;
}
