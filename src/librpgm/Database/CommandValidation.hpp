#pragma once

#include <algorithm>
#include <initializer_list>
#include <limits>
#include <nlohmann/json.hpp>

// Check the fields read by CommandParser and its command constructors before
// assigning a typed representation. Keep trailing engine/plugin extensions.
[[nodiscard]] inline bool validCommandParameters(int code, const nlohmann::ordered_json& parameters) {
  using Json = nlohmann::ordered_json;
  if (!parameters.is_array()) {
    return false;
  }

  const auto integer = [](const Json& value) {
    return value.is_number_integer() && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max();
  };

  enum Field {
    Integer,
    Boolean,
    String,
    Object,
    Array,
    Unused
  };

  const auto has = [&](std::initializer_list<Field> fields) {
    if (parameters.size() < fields.size()) {
      return false;
    }

    size_t index = 0;
    for (const auto field : fields) {
      const auto& value = parameters[index++];
      switch (field) {
      case Integer:
        if (!integer(value)) {
          return false;
        }

        break;
      case Boolean:
        if (!value.is_boolean()) {
          return false;
        }

        break;
      case String:
        if (!value.is_string()) {
          return false;
        }

        break;
      case Object:
        if (!value.is_object()) {
          return false;
        }

        break;
      case Array:
        if (!value.is_array()) {
          return false;
        }

        break;
      case Unused:
        break;
      }
    }

    return true;
  };

  const auto audio = [&](const Json& value) {
    if (!value.is_object() || !value.contains("name") || !value["name"].is_string()) {
      return false;
    }

    for (auto key : {"pan", "pitch", "volume"}) {
      if (value.contains(key) && !integer(value[key])) {
        return false;
      }
    }

    return true;
  };

  const auto color = [&](const Json& value, size_t count) {
    return value.is_array() && value.size() >= count && std::ranges::all_of(value, integer);
  };

  const auto movement = [&](const Json& step) {
    // A movement step has no event block depth. Serializing its optional indent can produce null.
    const auto operation = step.find("code");
    const auto depth = step.find("indent");
    if (operation == step.end() || !integer(*operation) || (depth != step.end() && !depth->is_null() && !integer(*depth))) {
      return false;
    }

    const int movementCode = operation->get<int>();
    if (movementCode < 0 || movementCode > 45) {
      return false;
    }

    const auto args = step.find("parameters");
    return validCommandParameters(movementCode, args == step.end() ? Json::array() : *args);
  };
  if (code >= 1 && code <= 45) {
    switch (code) {
    case 14:
      return has({Integer, Integer});
    case 15:
    case 27:
    case 28:
    case 29:
    case 30:
    case 42:
    case 43:
      return has({Integer});
    case 41:
      return has({String, Integer});
    case 44:
      return has({Object}) && audio(parameters[0]);
    case 45:
      return has({String});
    default:
      return true;
    }
  }

  switch (code) {
  case 0:
  case 112:
  case 113:
  case 115:
  case 206:
  case 214:
  case 217:
  case 221:
  case 222:
  case 243:
  case 244:
  case 251:
  case 340:
  case 351:
  case 352:
  case 353:
  case 354:
  case 403:
  case 404:
  case 411:
  case 412:
  case 413:
  case 601:
  case 602:
  case 603:
  case 604:
    return true;
  case 101:
    return has({String, Integer, Integer, Integer}) && (parameters.size() < 5 || parameters[4].is_string());
  case 102:
    if (!has({Array, Integer}) || parameters[0].empty() || !std::ranges::all_of(parameters[0], [](const Json& value) {
          return value.is_string();
        })) {
      return false;
    }

    for (size_t i = 2; i < 5 && i < parameters.size(); ++i) {
      if (!integer(parameters[i])) {
        return false;
      }
    }

    return true;
  case 111: {
    if (!has({Integer})) {
      return false;
    }

    switch (parameters[0].get<int>()) {
    case 0:
    case 3:
    case 6:
    case 7:
      return has({Integer, Integer, Integer});
    case 1:
      return has({Integer, Integer, Integer, Integer, Integer});
    case 2:
      return has({Integer, String, Integer});
    case 4:
      if (!has({Integer, Integer, Integer})) {
        return false;
      }

      switch (parameters[2].get<int>()) {
      case 0:
        return true;
      case 1:
        return has({Integer, Integer, Integer, String});
      case 2:
      case 3:
      case 4:
      case 5:
      case 6:
        return has({Integer, Integer, Integer, Integer});
      default:
        return false;
      }
    case 5:
      return has({Integer, Integer, Integer}) && (parameters[2] == 0 || (parameters[2] == 1 && has({Integer, Integer, Integer, Integer})));
    case 8:
    case 13:
      return has({Integer, Integer});
    case 9:
    case 10:
      return has({Integer, Integer, Boolean});
    case 11:
    case 12:
      return has({Integer, String});
    default:
      return false;
    }
  }
  case 122: {
    if (!has({Integer, Integer, Integer, Integer})) {
      return false;
    }

    switch (parameters[3].get<int>()) {
    case 0:
    case 1:
      return has({Integer, Integer, Integer, Integer, Integer});
    case 2:
      return has({Integer, Integer, Integer, Integer, Integer, Integer});
    case 3:
      return has({Integer, Integer, Integer, Integer, Integer, Integer, Integer});
    case 4:
      return has({Integer, Integer, Integer, Integer, String});
    default:
      return false;
    }
  }
  case 124:
    return has({Integer}) && (parameters[0] == 1 || (parameters[0] == 0 && has({Integer, Integer})));
  case 132:
  case 133:
  case 139:
  case 241:
  case 245:
  case 249:
  case 250:
    return has({Object}) && audio(parameters[0]);
  case 140:
    return has({Integer, Object}) && audio(parameters[1]);
  case 138:
    return has({Array}) && color(parameters[0], 3);
  case 205: {
    if (!has({Integer, Object})) {
      return false;
    }

    const auto& route = parameters[1];
    for (auto key : {"repeat", "skippable", "wait"}) {
      if (route.contains(key) && !route[key].is_boolean()) {
        return false;
      }
    }

    const auto list = route.find("list");
    return list != route.end() && list->is_array() && !list->empty() && std::ranges::all_of(*list, movement);
  }
  case 505:
    return parameters.size() == 1 && movement(parameters[0]);
  case 223:
  case 224:
    return has({Array, Integer, Boolean}) && color(parameters[0], 4);
  case 234:
    return has({Integer, Array, Integer, Boolean}) && color(parameters[1], 4);
  case 231:
    return has({Integer, String, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Integer});
  case 232:
    return has({Integer, Unused, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Integer, Boolean});
  case 236:
    return has({String, Integer, Integer, Boolean}) && (parameters[0] == "none" || parameters[0] == "rain" || parameters[0] == "storm" || parameters[0] == "snow");
  case 283:
    return has({String, String});
  case 284:
    return has({String, Boolean, Boolean, Integer, Integer});
  case 301:
    return has({Integer, Integer, Boolean, Boolean});
  case 322:
    return has({Integer, String, Integer, String, Integer, String});
  case 323:
    return has({Integer, String, Integer});
  case 357:
    return has({String, String, String, Object});
  case 105:
    return has({Integer, Boolean});
  case 108:
  case 118:
  case 119:
  case 261:
  case 355:
  case 356:
  case 401:
  case 405:
  case 408:
  case 655:
  case 657:
    return has({String});
  case 123:
    return has({String, Integer});
  case 320:
  case 324:
  case 325:
  case 402:
    return has({Integer, String});
  case 117:
  case 134:
  case 135:
  case 136:
  case 137:
  case 211:
  case 216:
  case 230:
  case 235:
  case 242:
  case 246:
  case 281:
  case 282:
  case 334:
  case 335:
    return has({Integer});
  case 103:
  case 104:
  case 233:
  case 303:
  case 314:
  case 336:
    return has({Integer, Integer});
  case 129:
  case 212:
  case 213:
  case 321:
  case 337:
    return has({Integer, Integer, Boolean});
  case 121:
  case 125:
  case 204:
  case 319:
  case 333:
    return has({Integer, Integer, Integer});
  case 225:
    return has({Integer, Integer, Integer, Boolean});
  case 126:
  case 313:
  case 318:
  case 332:
  case 339:
  case 342:
  case 605:
    return has({Integer, Integer, Integer, Integer});
  case 127:
  case 128:
  case 302:
  case 331:
    return has({Integer, Integer, Integer, Integer, Boolean});
  case 202:
  case 203:
  case 285:
  case 312:
  case 326:
    return has({Integer, Integer, Integer, Integer, Integer});
  case 311:
  case 315:
  case 316:
    return has({Integer, Integer, Integer, Integer, Integer, Boolean});
  case 201:
  case 317:
    return has({Integer, Integer, Integer, Integer, Integer, Integer});
  default:
    return false;
  }
}
