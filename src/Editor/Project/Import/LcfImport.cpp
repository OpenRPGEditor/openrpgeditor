#include "Editor/Project/Import/LcfImport.hpp"

#include "Database/EventCode.hpp"
#include "Database/LcfMapping.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <functional>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
using Json = LcfImport::Json;
using Mode = LcfImport::Mode;
using Request = LcfImport::Request;
using Change = LcfImport::Change;
using glacier::tr;
using glacier::trFormat;

const Json& field(const Json& object, std::string_view key) {
  static const Json missing;
  const auto item = object.find(key);
  return item == object.end() ? missing : *item;
}

int number(const Json& value, int fallback = -1) {
  if (value.is_number_unsigned()) {
    const auto raw = value.get<Json::number_unsigned_t>();
    return std::in_range<int>(raw) ? static_cast<int>(raw) : fallback;
  }

  if (value.is_number_integer()) {
    const auto raw = value.get<Json::number_integer_t>();
    return std::in_range<int>(raw) ? static_cast<int>(raw) : fallback;
  }

  if (value.is_string()) {
    const auto& text = value.get_ref<const std::string&>();
    int result{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (error == std::errc{} && end == text.data() + text.size()) {
      return result;
    }
  }

  return fallback;
}

bool contains(const Json& array, int index) {
  return array.is_array() && index >= 0 && static_cast<std::size_t>(index) < array.size();
}

struct Conversion {
  using Ids = std::map<int, int>;

  Request request;
  std::reference_wrapper<const Json> mappings;
  std::set<std::string> warnings;
  Ids events;
  Ids switches;
  Ids variables;
  Ids commons;
  Ids actors;
  Ids states;

  Conversion(const Request& selection, const Json& mapping)
  : request(selection)
  , mappings(mapping) {
    const auto load = [&](Ids& ids, const char* key) {
      for (const auto& pair : field(mapping, key)) {
        if (contains(pair, 1) && number(pair.at(0)) > 0 && number(pair.at(1)) > 0) {
          ids.emplace(number(pair.at(0)), number(pair.at(1)));
        }
      }
    };

    load(switches, rpgm::LcfMapping::SWITCHES.key);
    load(variables, rpgm::LcfMapping::VARIABLES.key);
    load(commons, rpgm::LcfMapping::COMMON_EVENTS.key);
    load(actors, rpgm::LcfMapping::ACTORS.key);
    load(states, rpgm::LcfMapping::STATES.key);
  }

  void mapName(Json& name, const char* key) const {
    if (!name.is_string() || name.get_ref<const std::string&>().empty()) {
      return;
    }

    const auto& replacement = field(field(mappings.get(), key), name.get_ref<const std::string&>());
    if (replacement.is_string() && !replacement.get_ref<const std::string&>().empty()) {
      name = replacement;
    }
  }

  void mapId(Json& value, const Ids& ids) {
    const auto id = number(value);
    if (id <= 0) {
      return;
    }

    if (const auto item = ids.find(id); item != ids.end()) {
      value = item->second;
    } else {
      warnings.emplace(tr("Some references have no mapping and kept their source IDs."));
    }
  }

  bool mapRange(Json& first, Json& last, const Ids& ids) {
    const int begin = number(first);
    const int end = number(last);
    if (begin < 1 || end < begin) {
      return false;
    }

    // A single MV/MZ control command can only address a contiguous range.
    // Check the explicit entries and gaps without expanding a large range.
    const auto start = ids.find(begin);
    const int shift = start == ids.end() ? 0 : start->second - begin;
    int mapped = 0;
    for (auto entry = ids.lower_bound(begin); entry != ids.end() && entry->first <= end; ++entry) {
      if (entry->second - entry->first != shift) {
        return false;
      }

      ++mapped;
    }

    if (mapped != end - begin + 1) {
      if (shift != 0) {
        return false;
      }

      warnings.emplace(tr("Some references have no mapping and kept their source IDs."));
    }

    first = begin + shift;
    last = end + shift;
    return true;
  }

  bool character(Json& target) const {
    const int id = number(target, -2);
    if (id == -1 || id == 0) {
      return true;
    }

    const auto item = events.find(id);
    if (item == events.end()) {
      return false;
    }

    target = item->second;
    return true;
  }

  bool translate(EventCode code, Json& args) {
    const auto size = args.size();
    switch (code) {
    case EventCode::Show_Text:
      if (request.mz && size == 4) {
        args.push_back("");
      }

      break;
    case EventCode::Common_Event:
      if (size > 0) {
        mapId(args.at(0), commons);
      }

      break;
    case EventCode::Control_Switches:
      return size >= 3 && mapRange(args.at(0), args.at(1), switches);
    case EventCode::Control_Variables:
      if (size < 5 || !mapRange(args.at(0), args.at(1), variables)) {
        return false;
      }

      if (args.at(3) == 1) {
        mapId(args.at(4), variables);
      }

      break;
    case EventCode::Change_Gold:
    case EventCode::Change_Items: {
      const int operand = code == EventCode::Change_Gold ? 2 : 3;
      if (contains(args, operand) && args.at(operand - 1) == 1) {
        mapId(args.at(operand), variables);
      }

      break;
    }
    case EventCode::Transfer_Player:
      if (size > 1 && args.at(0) == 0 && request.sourceMap > 0 && args.at(1) == request.sourceMap) {
        args.at(1) = request.targetMap;
      } else {
        warnings.emplace(tr("Check transfer destinations in the new project."));
      }

      break;
    case EventCode::Set_Event_Location:
      if (size < 4 || !character(args.at(0))) {
        return false;
      }

      if (args.at(1) == 2) {
        return character(args.at(2));
      }

      if (args.at(1) == 1) {
        mapId(args.at(2), variables);
        mapId(args.at(3), variables);
      }

      break;
    case EventCode::Show_Animation:
      return size > 0 && character(args.at(0));
    case EventCode::Show_Picture:
      if (size > 1) {
        mapName(args.at(1), rpgm::LcfMapping::IMAGES.key);
      }

      break;
    case EventCode::Play_SE:
      if (size > 0 && args.at(0).contains("name")) {
        mapName(args.at(0).at("name"), rpgm::LcfMapping::SOUNDS.key);
      }

      break;
    case EventCode::Change_HP:
    case EventCode::Change_MP:
    case EventCode::Change_State:
    case EventCode::Recover_All:
    case EventCode::Change_EXP:
      if (size > 1) {
        mapId(args.at(1), args.at(0) == 1 ? variables : actors);
      }

      if (code == EventCode::Change_State && size > 3) {
        mapId(args.at(3), states);
      } else if (size > 4 && args.at(3) == 1) {
        mapId(args.at(4), variables);
      }

      break;
    case EventCode::Script:
    case EventCode::Next_Script:
      return false;
    default:
      break;
    }

    return true;
  }

  bool commands(Json& list) {
    if (!list.is_array()) {
      return false;
    }

    int loops = 0;
    for (auto& row : list) {
      const int raw = number(field(row, "code"));
      const int indent = number(field(row, "indent"));
      if (raw < 0 || indent < 0 || !field(row, "code").is_number_integer() || !field(row, "indent").is_number_integer() || !field(row, "parameters").is_array()) {
        return false;
      }

      const auto code = static_cast<EventCode>(raw);
      auto& args = row.at("parameters");
      if (code == EventCode::Comment && !args.empty() && args.at(0).is_string() && args.at(0).get_ref<const std::string&>().starts_with("LCF ")) {
        warnings.emplace(tr("Unsupported commands are preserved as comments."));
      }

      // The converter does not emit choice or conditional branch openers.
      // Keep their bodies inert instead of executing both arms unconditionally.
      if (indent > loops || code == EventCode::End_del_ShowChoices || code == EventCode::Else || code == EventCode::End || (code == EventCode::Break_Loop && loops == 0) || !translate(code, args)) {
        warnings.emplace(tr("Unresolved commands or branches were converted to comments."));
        const auto note = "LCF " + row.dump(-1, ' ', false, Json::error_handler_t::replace);
        row = {{"code", magic_enum::enum_integer(EventCode::Comment)}, {"indent", loops}, {"parameters", Json::array({note})}};
      } else if (code == EventCode::Loop) {
        ++loops;
      } else if (code == EventCode::Repeat_Above) {
        if (loops == 0) {
          return false;
        }

        --loops;
      }
    }

    if (loops != 0) {
      return false;
    }

    if (list.empty() || list.back().at("code") != magic_enum::enum_integer(EventCode::Event_Dummy) || list.back().at("indent") != 0) {
      list.push_back({{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", Json::array()}});
    }

    return true;
  }

  bool page(Json& page, bool commandsOnly) {
    if (!page.contains("list") || !commands(page.at("list"))) {
      return false;
    }

    if (commandsOnly) {
      return true;
    }

    if (!field(page, "image").is_object() || !field(page, "conditions").is_object() || !field(field(page, "moveRoute"), "list").is_array()) {
      return false;
    }

    auto& image = page.at("image");
    if (image.contains("characterName")) {
      mapName(image.at("characterName"), rpgm::LcfMapping::CHARACTERS.key);
    }

    if (field(image, "pattern") == 3) {
      image.at("pattern") = 1;
    }

    auto& conditions = page.at("conditions");
    const auto remap = [&](const char* enabled, const char* key, const Ids& ids) {
      if (field(conditions, enabled) == true && conditions.contains(key)) {
        mapId(conditions.at(key), ids);
      }
    };

    remap("switch1Valid", "switch1Id", switches);
    remap("switch2Valid", "switch2Id", switches);
    remap("variableValid", "variableId", variables);
    remap("actorValid", "actorId", actors);
    auto& route = page.at("moveRoute").at("list");
    for (auto& item : route) {
      const int raw = number(field(item, "code"));
      if (raw < 0 || !field(item, "code").is_number_integer() || !field(item, "parameters").is_array()) {
        return false;
      }

      const auto code = static_cast<EventCode>(raw);
      auto& args = item.at("parameters");
      if ((code == EventCode::Switch_ON || code == EventCode::Switch_OFF) && !args.empty()) {
        mapId(args.at(0), switches);
      } else if (code == EventCode::Change_Image && !args.empty()) {
        mapName(args.at(0), rpgm::LcfMapping::CHARACTERS.key);
      } else if (code == EventCode::Play_SE_del_Movement && !args.empty() && args.at(0).contains("name")) {
        mapName(args.at(0).at("name"), rpgm::LcfMapping::SOUNDS.key);
      } else if (code == EventCode::Script_del_Movement) {
        warnings.emplace(tr("Unsupported movement steps were omitted."));
      }
    }

    std::erase_if(route.get_ref<Json::array_t&>(), [](const Json& item) {
      return field(item, "code") == magic_enum::enum_integer(EventCode::Script_del_Movement);
    });
    if (route.empty() || route.back().at("code") != magic_enum::enum_integer(EventCode::Event_Dummy)) {
      route.push_back({{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"parameters", Json::array()}});
    }

    return true;
  }
};

Change failure(std::string error) {
  Change change;
  change.error = std::move(error);
  return change;
}

Change commonEvent(Conversion& conversion, const Json& source, const Json& target) {
  const auto& request = conversion.request;
  const int id = request.targetId;
  if (request.sourceId <= 0 || number(field(source, "id")) != request.sourceId || !field(source, "name").is_string() || id < 1 || !contains(target, id) || !target.at(id).is_object()) {
    return failure(tr("Select a source and an existing destination common event."));
  }

  Change change;
  change.id = id;
  change.before = target.at(id);
  change.after = change.before;
  auto& event = change.after;
  event.update({{"id", id}, {"name", source.at("name")}, {"list", field(source, "event_commands")}});
  conversion.commons[request.sourceId] = id;
  if (!conversion.commands(event.at("list"))) {
    return failure(tr("The common event command list is invalid."));
  }

  const int trigger = number(field(source, "trigger"));
  const bool gated = field(source, "switch_flag") == "T" || field(source, "switch_flag") == true;
  const bool automatic = (trigger == 3 || trigger == 4) && gated && number(field(source, "switch_id")) > 0;
  event.update({{"trigger", automatic ? trigger - 2 : 0}, {"switchId", automatic ? number(field(source, "switch_id")) : 1}});
  if (automatic) {
    conversion.mapId(event.at("switchId"), conversion.switches);
  } else if (trigger != 5) {
    conversion.warnings.emplace(tr("This trigger has no equivalent. The common event must be called explicitly."));
  }

  return change;
}

Change appendPage(Conversion& conversion, const Json& source, const Json& target) {
  const auto& request = conversion.request;
  const auto& events = field(target, "events");
  const int id = request.targetId;
  if (id < 1 || !contains(events, id) || !field(events.at(id), "pages").is_array()) {
    return failure(tr("Select an existing destination event."));
  }

  const auto& pages = field(source, "pages");
  if (!contains(pages, request.sourcePage)) {
    return failure(tr("Select a source page."));
  }

  conversion.events.emplace(request.sourceId, id);
  auto page = pages.at(request.sourcePage);
  const bool commandsOnly = request.mode == Mode::Commands;
  if (!conversion.page(page, commandsOnly)) {
    return failure(tr("The source page is invalid."));
  }

  Change change;
  change.id = id;
  change.before = events;
  change.after = events;
  auto& destination = change.after.at(id).at("pages");
  if (commandsOnly) {
    const int index = request.targetPage;
    if (!contains(destination, index) || !field(destination.at(index), "list").is_array()) {
      return failure(tr("Select an existing destination page."));
    }

    auto& list = destination.at(index).at("list");
    if (!list.empty() && field(list.back(), "code") == magic_enum::enum_integer(EventCode::Event_Dummy) && field(list.back(), "indent") == 0) {
      list.erase(list.end() - 1);
    }

    const auto& commands = page.at("list");
    list.insert(list.end(), commands.begin(), commands.end());
  } else {
    destination.push_back(std::move(page));
  }

  return change;
}

Change appendEvents(Conversion& conversion, const Json& source, const Json& target) {
  const auto& request = conversion.request;
  const auto& events = field(target, "events");
  const int width = number(field(target, "width"));
  const int height = number(field(target, "height"));
  if (!events.is_array() || events.size() >= std::numeric_limits<int>::max() || width <= 0 || height <= 0) {
    return failure(tr("Open a destination map first."));
  }

  Change change;
  change.before = events;
  change.after = events;
  if (change.after.empty()) {
    change.after.push_back(nullptr);
  }

  std::set<std::pair<int, int>> occupied;
  for (const auto& event : events) {
    if (event.is_object()) {
      occupied.emplace(number(field(event, "x")), number(field(event, "y")));
    }
  }

  // Resolve all IDs before visiting commands. A page can refer to a later
  // event, and both map arrays can contain holes.
  int next = 1;
  for (const auto& event : source) {
    const int old = number(field(event, "id"));
    if (request.mode == Mode::Event && old != request.sourceId) {
      continue;
    }

    while (contains(change.after, next) && !change.after.at(next).is_null()) {
      ++next;
    }

    if (next == std::numeric_limits<int>::max() || old < 1 || !conversion.events.emplace(old, next).second) {
      return failure(tr("Invalid or duplicate source event ID."));
    }

    const int tileX = number(field(event, "x"));
    const int tileY = number(field(event, "y"));
    if (tileX < 0 || tileY < 0 || tileX >= width || tileY >= height) {
      return failure(trFormat("Event {} at ({}, {}) is outside the destination map.", old, tileX, tileY));
    }

    if (!occupied.emplace(tileX, tileY).second) {
      conversion.warnings.emplace(tr("Multiple events will occupy the same tile."));
    }

    if (!field(event, "pages").is_array() || event.at("pages").empty() || !field(event, "name").is_string()) {
      return failure(trFormat("Invalid source event {}.", old));
    }

    if (change.id == 0) {
      change.id = next;
    }

    Json record{{"id", next}, {"name", event.at("name")}, {"note", ""}, {"x", tileX}, {"y", tileY}, {"pages", event.at("pages")}};
    if (contains(change.after, next)) {
      change.after.at(next) = std::move(record);
    } else {
      change.after.push_back(std::move(record));
    }

    ++next;
  }

  if (change.id == 0) {
    return failure(tr("Select a source event or a map with events."));
  }

  for (const auto& [old, id] : conversion.events) {
    for (auto& page : change.after.at(id).at("pages")) {
      if (!conversion.page(page, false)) {
        return failure(trFormat("Invalid page on source event {}.", old));
      }
    }
  }

  return change;
}
} // namespace

LcfImport::Change LcfImport::prepare(const Request& request, const Json& source, const Json& target, const Json& mappings) {
  Conversion conversion(request, mappings);
  Change change;
  if (request.mode == Mode::Common) {
    change = commonEvent(conversion, source, target);
  } else if (!source.is_array() || request.sourceMap <= 0 || request.targetMap <= 0) {
    return failure(tr("Select a source and destination map."));
  } else if (request.mode == Mode::Page || request.mode == Mode::Commands) {
    const auto selected = std::ranges::find_if(source, [&](const Json& item) {
      return number(field(item, "id")) == request.sourceId;
    });
    if (selected == source.end() || request.sourceId <= 0) {
      return failure(tr("Select a source event."));
    }

    change = appendPage(conversion, *selected, target);
  } else {
    change = appendEvents(conversion, source, target);
  }

  if (change && change.before == change.after) {
    return failure(tr("There are no changes to import."));
  }

  change.warnings.assign(conversion.warnings.begin(), conversion.warnings.end());
  return change;
}
} // namespace editor
