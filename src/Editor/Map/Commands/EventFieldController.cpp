#include "Editor/Map/Commands/EventFieldController.hpp"
#include "Database/EventCode.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
constexpr int MZ_PLUGIN = std::to_underlying(EventCode::Plugin_Command_del_MZ);
using Item = std::pair<int, const char*>;
using Options = std::vector<Item>;
const std::array<Json, 14> CONDITION_DEFAULTS{
    {
        {0, 1, 0},
        {1, 1, 0, 0, 0},
        {2, "A", 0},
        {3, 60, 0},
        {4, 1, 0},
        {5, 0, 0},
        {6, -1, 2},
        {7, 0, 0},
        {8, 1},
        {9, 1, false},
        {10, 1, false},
        {11, "ok"},
        {12, ""},
        {13, 0},
    },
};

const Options ON_OFF{{0, trNoop("ON")}, {1, trNoop("OFF")}};
const Options CHANGE{{0, trNoop("Increase")}, {1, trNoop("Decrease")}};
const Options SOURCE{{0, trNoop("Constant")}, {1, trNoop("Variable")}};
const Options DIRECTIONS{{0, trNoop("Retain")}, {2, trNoop("Down")}, {4, trNoop("Left")}, {6, trNoop("Right")}, {8, trNoop("Up")}};

} // namespace

void EventFieldController::reset() {
  m_conditions.clear();
  m_fields.clear();
  m_operands.clear();
}

void EventFieldController::load(int code) {
  m_code = code;
  rebuild();
}

void EventFieldController::select(size_t row, size_t option) {
  if (row >= m_fields.size()) {
    return;
  }

  auto& args = m_command.get().at("parameters");
  const auto& field = m_fields.at(row);
  auto& value = fieldValue(field);
  if (value.is_boolean()) {
    if (option <= 1) {
      value = option == 1;
    }

    return;
  }

  if (option >= field.options.size() || !value.is_number_integer()) {
    return;
  }

  const int next = field.options.at(option).first;
  if (m_code == 111 && field.index == 0) {
    m_conditions[value.get<int>()] = args;
    const auto saved = m_conditions.find(next);
    args = saved != m_conditions.end() ? saved->second : CONDITION_DEFAULTS.at(next);
    rebuild();
    return;
  }

  // Keep each source's draft independent, including zero coordinates and the entire party.
  const int condition = m_code == std::to_underlying(EventCode::Conditional_Branch) ? args.at(0).get<int>() : 0;
  const size_t first = field.index + 1;
  const size_t limit = std::min(args.size(), first + field.dependents);
  for (size_t index = first; index < limit; ++index) {
    auto& operand = args.at(index);
    if (!operand.is_number_integer()) {
      continue;
    }

    m_operands.insert_or_assign(std::tuple{m_code, condition, index, value.get<int>()}, operand);
    const auto saved = m_operands.find({m_code, condition, index, next});
    if (saved != m_operands.end()) {
      operand = saved->second;
    } else if (next == 1 && (operand < 1 || operand > ObjectLimits::UNLIMITED)) {
      operand = 1;
    }
  }

  value = next;
  if (m_code == 111 && field.index == 2 && (args.at(0) == 4 || args.at(0) == 5) && args.at(2) != 0) {
    const bool name = args.at(0) == 4 && args.at(2) == 1;
    if (args.size() < 4) {
      args.push_back(name ? Json("") : Json(1));
    } else if (args.at(3).is_string() != name) {
      args.at(3) = name ? Json("") : Json(1);
    }
  }

  if (m_code == 124 && next == 0 && m_command.get().at("parameters").size() == 1) {
    m_command.get().at("parameters").push_back(60);
  }

  rebuild();
}

void EventFieldController::rebuild() {
  m_fields.clear();
  if (!m_command.get().contains("parameters") || !m_command.get().at("parameters").is_array()) {
    return;
  }

  auto& args = m_command.get().at("parameters");
  auto field = [&](size_t index, const char* label, int low = 0, int high = 9999, Options options = {}, size_t dependents = 0) {
    if (index >= args.size()) {
      return;
    }

    const auto& value = args.at(index);
    if (!value.is_number_integer() && !value.is_string() && !value.is_boolean()) {
      return;
    }

    m_fields.push_back({.index = index, .label = label, .low = low, .high = high, .options = std::move(options), .key = {}, .component = {}, .dependents = dependents});
  };

  const auto reference = [&](size_t index, const char* label, int minimum = 1) {
    field(index, label, minimum, ObjectLimits::UNLIMITED);
  };

  auto select = [&](size_t index, const char* label, Options options, size_t dependents = 0) {
    field(index, label, 0, 0, std::move(options), dependents);
  };

  auto is = [&](size_t index, int value) {
    return index < args.size() && args.at(index) == value;
  };

  const auto quantity = [&](size_t index) {
    select(index, trNoop("Operation"), CHANGE);
    select(index + 1, trNoop("Amount source"), SOURCE, 1);
    field(index + 2, is(index + 1, 1) ? trNoop("Variable ID") : trNoop("Amount"), is(index + 1, 1) ? 1 : 0, is(index + 1, 1) ? ObjectLimits::UNLIMITED : 99999999);
  };

  switch (m_code) {
  default:
    break;
  case 127:
  case 128:
    reference(0, m_code == 127 ? trNoop("Weapon ID") : trNoop("Armor ID"));
    quantity(1);
    field(4, trNoop("Include equipment"));
    break;
  case 129:
    reference(0, trNoop("Actor ID"));
    select(1, trNoop("Operation"), {{0, trNoop("Add")}, {1, trNoop("Remove")}});
    field(2, trNoop("Initialize"));
    break;
  case 134:
  case 135:
  case 136:
  case 137:
  case 281:
    select(0, trNoop("Access"), {{0, trNoop("Enable")}, {1, trNoop("Disable")}});
    break;
  case 138:
  case 223:
  case 224:
  case 234: {
    const size_t offset = m_code == 234 ? 1 : 0;
    if (offset != 0) {
      field(0, trNoop("Picture ID"), 1, 100);
    }

    if (args.size() > offset && args.at(offset).is_array()) {
      const auto& color = args.at(offset);
      constexpr std::array labels{trNoop("Red"), trNoop("Green"), trNoop("Blue"), trNoop("Gray")};
      for (size_t index = 0; index < color.size() && index < 4; ++index) {
        if (color.at(index).is_number_integer()) {
          m_fields.push_back({
              .index = offset,
              .label = index == 3 && m_code == 224 ? trNoop("Intensity") : labels.at(index),
              .low = index == 3 || m_code == 224 ? 0 : -255,
              .high = 255,
              .options = {},
              .key = {},
              .component = index,
          });
        }
      }
    }

    if (m_code != 138) {
      field(offset + 1, trNoop("Frames"), 1, 999);
      field(offset + 2, trNoop("Wait for completion"));
    }

    break;
  }
  case 202:
    select(0, trNoop("Vehicle"), {{0, trNoop("Boat")}, {1, trNoop("Ship")}, {2, trNoop("Airship")}});
    select(1, trNoop("Destination"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}}, 3);
    reference(2, is(1, 1) ? trNoop("Map variable ID") : trNoop("Map ID"));
    field(3, is(1, 1) ? trNoop("X variable ID") : trNoop("X"), is(1, 1) ? 1 : 0, is(1, 1) ? ObjectLimits::UNLIMITED : 9999);
    field(4, is(1, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(1, 1) ? 1 : 0, is(1, 1) ? ObjectLimits::UNLIMITED : 9999);
    break;
  case 203: {
    reference(0, trNoop("Event ID (0 this event)"), 0);
    select(1, trNoop("Destination"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}, {2, trNoop("Exchange")}}, 2);
    const char* const coordinate = is(1, 1) ? trNoop("X variable ID") : trNoop("X");
    field(2, is(1, 2) ? trNoop("Exchange with event") : coordinate, is(1, 1) ? 1 : 0, is(1, 0) ? 9999 : ObjectLimits::UNLIMITED);

    if (!is(1, 2)) {
      field(3, is(1, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(1, 1) ? 1 : 0, is(1, 1) ? ObjectLimits::UNLIMITED : 9999);
    }

    select(4, trNoop("Direction"), DIRECTIONS);
    break;
  }
  case 204:
    select(0, trNoop("Direction"), {{2, trNoop("Down")}, {4, trNoop("Left")}, {6, trNoop("Right")}, {8, trNoop("Up")}});
    field(1, trNoop("Distance"), 1, 100);
    field(2, trNoop("Speed"), 1, 6);
    field(3, trNoop("Wait for completion"));
    break;
  case 211:
  case 216:
    select(0, trNoop("State"), ON_OFF);
    break;
  case 212:
  case 213:
    reference(0, trNoop("Character ID"), -1);
    field(1, m_code == 212 ? trNoop("Animation ID") : trNoop("Balloon ID"), 1, m_code == 212 ? ObjectLimits::UNLIMITED : 9999);
    field(2, trNoop("Wait for completion"));
    break;
  case 225:
    field(0, trNoop("Power"), 1, 9);
    field(1, trNoop("Speed"), 1, 9);
    field(2, trNoop("Frames"), 1, 999);
    field(3, trNoop("Wait for completion"));
    break;
  case 231:
  case 232:
    field(0, trNoop("Picture ID"), 1, 100);
    if (m_code == 231) {
      field(1, trNoop("Picture name"));
    }

    select(2, trNoop("Origin"), {{0, trNoop("Upper left")}, {1, trNoop("Center")}});
    select(3, trNoop("Position"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}}, 2);
    field(4, is(3, 1) ? trNoop("X variable ID") : trNoop("X"), is(3, 1) ? 1 : -9999, is(3, 1) ? ObjectLimits::UNLIMITED : 9999);
    field(5, is(3, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(3, 1) ? 1 : -9999, is(3, 1) ? ObjectLimits::UNLIMITED : 9999);
    field(6, trNoop("Width (%)"), -2000, 2000);
    field(7, trNoop("Height (%)"), -2000, 2000);
    field(8, trNoop("Opacity"), 0, 255);
    select(9, trNoop("Blend mode"), {{0, trNoop("Normal")}, {1, trNoop("Additive")}, {2, trNoop("Multiply")}, {3, trNoop("Screen")}});
    if (m_code == 232) {
      field(10, trNoop("Frames"), 1, 999);
      field(11, trNoop("Wait for completion"));
      select(12, trNoop("Easing"), {{0, trNoop("Linear")}, {1, trNoop("Slow start")}, {2, trNoop("Slow end")}, {3, trNoop("Slow start and end")}});
    }

    break;
  case 233:
  case 235:
    field(0, trNoop("Picture ID"), 1, 100);
    if (m_code == 233) {
      field(1, trNoop("Speed"), -90, 90);
    }

    break;
  case 236:
    field(0, trNoop("Weather (none, rain, storm, snow)"));
    field(1, trNoop("Power"), 0, 9);
    field(2, trNoop("Frames"), 1, 999);
    field(3, trNoop("Wait for completion"));
    break;
  case 261:
    field(0, trNoop("Movie name"));
    break;
  case 282:
    reference(0, trNoop("Tileset ID"));
    break;
  case 283:
    field(0, trNoop("Floor image"));
    field(1, trNoop("Wall image"));
    break;
  case 284:
    field(0, trNoop("Parallax name"));
    field(1, trNoop("Loop horizontally"));
    field(2, trNoop("Loop vertically"));
    field(3, trNoop("Horizontal speed"), -32, 32);
    field(4, trNoop("Vertical speed"), -32, 32);
    break;
  case 302:
    select(0, trNoop("Type"), {{0, trNoop("Item")}, {1, trNoop("Weapon")}, {2, trNoop("Armor")}});
    reference(1, trNoop("Product ID"));
    select(2, trNoop("Price"), {{0, trNoop("Standard")}, {1, trNoop("Custom")}});
    if (is(2, 1)) {
      field(3, trNoop("Amount"), 0, 99999999);
    }

    field(4, trNoop("Purchase only"));
    break;
  case 303:
    reference(0, trNoop("Actor ID"));
    field(1, trNoop("Maximum characters"), 1, 16);
    break;
  case 311:
  case 312:
  case 313:
  case 314:
  case 315:
  case 316:
  case 317:
  case 318:
  case 326:
    select(0, trNoop("Actor"), {{0, trNoop("Direct")}, {1, trNoop("Variable")}}, 1);
    reference(1, is(0, 1) ? trNoop("Variable ID") : trNoop("Actor ID (0 entire party)"), is(0, 1) ? 1 : 0);
    if (m_code == 313 || m_code == 318) {
      select(2, trNoop("Operation"), {{0, trNoop("Add")}, {1, trNoop("Remove")}});
      reference(3, m_code == 313 ? trNoop("State ID") : trNoop("Skill ID"));
    } else if (m_code == 317) {
      select(2, trNoop("Parameter"),
             {
                 {0, trNoop("Max HP")},
                 {1, trNoop("Max MP")},
                 {2, trNoop("Attack")},
                 {3, trNoop("Defense")},
                 {4, trNoop("Magic attack")},
                 {5, trNoop("Magic defense")},
                 {6, trNoop("Agility")},
                 {7, trNoop("Luck")},
             });
      quantity(3);
    } else if (m_code != 314) {
      quantity(2);
      if (m_code == 311) {
        field(5, trNoop("Allow knockout"));
      }

      if (m_code == 315 || m_code == 316) {
        field(5, trNoop("Show level up"));
      }
    }

    break;
  case 319:
    reference(0, trNoop("Actor ID"));
    field(1, trNoop("Equipment type"), 1);
    reference(2, trNoop("Equipment ID (0 none)"), 0);
    break;
  case 320:
  case 324:
  case 325: {
    reference(0, trNoop("Actor ID"));
    const char* const identity = m_code == 324 ? trNoop("Nickname") : trNoop("Profile");
    field(1, m_code == 320 ? trNoop("Name") : identity);

    break;
  }
  case 321:
    reference(0, trNoop("Actor ID"));
    reference(1, trNoop("Class ID"));
    field(2, trNoop("Keep level"));
    break;
  case 322:
    reference(0, trNoop("Actor ID"));
    field(1, trNoop("Character sheet"));
    field(2, trNoop("Character index"), 0, 7);
    field(3, trNoop("Face sheet"));
    field(4, trNoop("Face index"), 0, 7);
    field(5, trNoop("Battler image"));
    break;
  case 323:
    select(0, trNoop("Vehicle"), {{0, trNoop("Boat")}, {1, trNoop("Ship")}, {2, trNoop("Airship")}});
    field(1, trNoop("Character sheet"));
    field(2, trNoop("Character index"), 0, 7);
    break;
  case 331:
  case 332:
  case 333:
  case 334:
  case 335:
  case 336:
  case 337:
  case 342:
    field(0, trNoop("Enemy index"), m_code == 335 || m_code == 336 ? 0 : -1, 7);
    if (m_code == 331 || m_code == 332 || m_code == 342) {
      quantity(1);
    }

    if (m_code == 331) {
      field(4, trNoop("Allow knockout"));
    }

    if (m_code == 333) {
      select(1, trNoop("Operation"), {{0, trNoop("Add")}, {1, trNoop("Remove")}});
      reference(2, trNoop("State ID"));
    }

    if (m_code == 336) {
      reference(1, trNoop("Enemy ID"));
    }

    if (m_code == 337) {
      reference(1, trNoop("Animation ID"));
      field(2, trNoop("All enemies"));
    }

    break;
  case 102:
    if (!args.empty() && args.at(0).is_array() && std::ranges::all_of(args.at(0), [](const Json& item) {
          return item.is_string();
        })) {
      m_fields.push_back({.index = 0, .label = trNoop("Choices (one per line)"), .low = 0, .high = 0, .options = {}, .key = {}, .component = {}});
    }

    field(1, trNoop("Cancel choice"), -2, 5);
    field(2, trNoop("Default choice"), -1, 5);
    select(3, trNoop("Position"), {{0, trNoop("Left")}, {1, trNoop("Middle")}, {2, trNoop("Right")}});
    select(4, trNoop("Background"), {{0, trNoop("Window")}, {1, trNoop("Dim")}, {2, trNoop("Transparent")}});
    break;
  case 103:
    reference(0, trNoop("Variable ID"));
    field(1, trNoop("Digits"), 1, 8);
    break;
  case 104:
    reference(0, trNoop("Variable ID"));
    select(1, trNoop("Item type"), {{1, trNoop("Regular Item")}, {2, trNoop("Key Item")}, {3, trNoop("Hidden Item A")}, {4, trNoop("Hidden Item B")}});
    break;
  case 105:
    field(0, trNoop("Speed"), 1, 8);
    field(1, trNoop("Disable fast-forward"));
    break;
  case 111: {
    static constexpr std::array labels{
        trNoop("Switch"), trNoop("Variable"), trNoop("Self Switch"), trNoop("Timer"), trNoop("Actor"),  trNoop("Enemy"),  trNoop("Character"),
        trNoop("Gold"),   trNoop("Item"),     trNoop("Weapon"),      trNoop("Armor"), trNoop("Button"), trNoop("Script"), trNoop("Vehicle"),
    };
    if (args.empty() || !args.at(0).is_number_integer() || args.at(0) < 0 || args.at(0) >= labels.size()) {
      break;
    }

    Options conditions;
    for (size_t index = 0; index < labels.size(); ++index) {
      conditions.emplace_back(static_cast<int>(index), labels.at(index));
    }

    select(0, trNoop("Condition"), std::move(conditions));
    const int type = args.at(0).get<int>();
    if (type == 0) {
      reference(1, trNoop("Switch ID"));
      select(2, trNoop("State"), ON_OFF);
    } else if (type == 1) {
      reference(1, trNoop("Variable ID"));
      select(2, trNoop("Compare with"), SOURCE, 1);
      field(3, is(2, 1) ? trNoop("Variable ID") : trNoop("Value"), is(2, 1) ? 1 : -99999999, is(2, 1) ? ObjectLimits::UNLIMITED : 99999999);
      select(4, trNoop("Comparison"), {{0, "="}, {1, "≥"}, {2, "≤"}, {3, ">"}, {4, "<"}, {5, "≠"}});
    } else if (type == 2) {
      field(1, trNoop("Self switch (A–D)"));
      select(2, trNoop("State"), ON_OFF);
    } else if (type == 3) {
      field(1, trNoop("Seconds"), 0, 5999);
      select(2, trNoop("Comparison"), {{0, trNoop("At least")}, {1, trNoop("At most")}});
    } else if (type == 4 || type == 5) {
      field(1, type == 4 ? trNoop("Actor ID") : trNoop("Enemy index"), type == 4 ? 1 : 0, type == 4 ? ObjectLimits::UNLIMITED : 7);
      if (type == 4) {
        select(2, trNoop("Test"), {{0, trNoop("In party")}, {1, trNoop("Name")}, {2, trNoop("Class")}, {3, trNoop("Skill")}, {4, trNoop("Weapon")}, {5, trNoop("Armor")}, {6, trNoop("State")}});
      } else {
        select(2, trNoop("Test"), {{0, trNoop("Appeared")}, {1, trNoop("State")}});
      }

      if (!is(2, 0)) {
        reference(3, type == 4 && is(2, 1) ? trNoop("Name") : trNoop("Condition ID"));
      }
    } else if (type == 13) {
      select(1, trNoop("Vehicle"), {{0, trNoop("Boat")}, {1, trNoop("Ship")}, {2, trNoop("Airship")}});
    } else if (type == 6) {
      reference(1, trNoop("Character ID"), -1);
      select(2, trNoop("Facing"), DIRECTIONS);
    } else if (type == 7) {
      field(1, trNoop("Gold"), 0, 99999999);
      select(2, trNoop("Comparison"), {{0, trNoop("At least")}, {1, trNoop("At most")}, {2, trNoop("Less than")}});
    } else {
      reference(1, labels.at(type), type == 8 || type == 9 || type == 10 ? 1 : 0);
      if (type == 9 || type == 10) {
        field(2, trNoop("Include equipment"));
      }

      if (type == 11) {
        select(2, trNoop("Button state"), {{0, trNoop("Pressed")}, {1, trNoop("Triggered")}, {2, trNoop("Repeated")}});
      }
    }

    break;
  }
  case 117:
    reference(0, trNoop("Common event ID"));
    break;
  case 122:
    reference(0, trNoop("First variable"));
    reference(1, trNoop("Last variable"));
    select(2, trNoop("Operation"), {{0, trNoop("Set")}, {1, trNoop("Add")}, {2, trNoop("Subtract")}, {3, trNoop("Multiply")}, {4, trNoop("Divide")}, {5, trNoop("Modulo")}});
    if (is(3, 0) || is(3, 1)) {
      select(3, trNoop("Operand"), SOURCE, 1);
    }

    if (is(3, 2)) {
      field(4, trNoop("Minimum"), -99999999, 99999999);
      field(5, trNoop("Maximum"), -99999999, 99999999);
    } else if (is(3, 3)) {
      reference(5, trNoop("Data ID"), 0);
      field(6, trNoop("Property"));
    } else {
      const char* const operand = is(3, 4) ? trNoop("Script") : trNoop("Value");
      field(4, is(3, 1) ? trNoop("Variable ID") : operand, is(3, 1) ? 1 : -99999999, is(3, 1) ? ObjectLimits::UNLIMITED : 99999999);
    }

    break;
  case 123:
    field(0, trNoop("Self switch (A–D)"));
    select(1, trNoop("State"), ON_OFF);
    break;
  case 124:
    select(0, trNoop("Timer"), {{0, trNoop("Start")}, {1, trNoop("Stop")}});
    if (is(0, 0)) {
      field(1, trNoop("Seconds"), 0, 5999);
    }

    break;
  case 125:
    quantity(0);
    break;
  case 126:
    reference(0, trNoop("Item ID"));
    quantity(1);
    break;
  case 140:
    select(0, trNoop("Vehicle"), {{0, trNoop("Boat")}, {1, trNoop("Ship")}, {2, trNoop("Airship")}});
    break;
  case 201:
    select(0, trNoop("Destination"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}}, 3);
    reference(1, is(0, 1) ? trNoop("Map variable ID") : trNoop("Map ID"));
    field(2, is(0, 1) ? trNoop("X variable ID") : trNoop("X"), is(0, 1) ? 1 : 0, is(0, 1) ? ObjectLimits::UNLIMITED : 9999);
    field(3, is(0, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(0, 1) ? 1 : 0, is(0, 1) ? ObjectLimits::UNLIMITED : 9999);
    select(4, trNoop("Direction"), DIRECTIONS);
    select(5, trNoop("Fade"), {{0, trNoop("Black")}, {1, trNoop("White")}, {2, trNoop("None")}});
    break;
  case 205:
    field(0, trNoop("Target (−1 player, 0 this event)"), -1);
    break;
  case 242:
  case 246:
    field(0, trNoop("Seconds"), 1, 60);
    break;
  case 301:
    select(0, trNoop("Encounter"), {{0, trNoop("Direct")}, {1, trNoop("Variable")}, {2, trNoop("Random encounter")}}, 1);
    if (!is(0, 2)) {
      reference(1, is(0, 1) ? trNoop("Variable ID") : trNoop("Troop ID"));
    }

    field(2, trNoop("Allow escape"));
    field(3, trNoop("Allow defeat"));
    break;
  case 357:
    field(0, trNoop("Plugin"));
    field(1, trNoop("Command"));
    field(2, trNoop("Display name"));
    if (args.size() > 3 && args.at(3).is_object()) {
      for (const auto& [key, value] : args.at(3).items()) {
        if (value.is_string()) {
          m_fields.push_back({.index = 3, .label = key, .low = 0, .high = 0, .options = {}, .key = key, .component = {}});
        }
      }
    }

    break;
  }
}

Json& EventFieldController::fieldValue(const Field& field) const {
  auto& value = m_command.get().at("parameters").at(field.index);
  if (field.component) {
    return value.at(*field.component);
  }

  return field.key ? value.at(*field.key) : value;
}

bool EventFieldController::edit(size_t row, std::string_view text) {
  if (row >= m_fields.size()) {
    return false;
  }

  const auto& field = m_fields.at(row);
  auto& value = fieldValue(field);
  if (value.is_string()) {
    value = std::string(text);
  } else if (value.is_array()) {
    Json choices = Json::array();
    while (true) {
      const auto newline = text.find('\n');
      choices.push_back(std::string(text.substr(0, newline)));
      if (newline == std::string_view::npos) {
        break;
      }

      text.remove_prefix(newline + 1);
    }

    value = std::move(choices);
  } else {
    int number{};
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto [ptr, error] = std::from_chars(begin, end, number);
    if (error != std::errc{} || ptr != end || number < field.low || number > field.high) {
      return false;
    }

    value = number;
  }

  return true;
}

std::string EventFieldController::error() const {
  if (m_fields.empty()) {
    return {};
  }

  const auto& args = m_command.get().at("parameters");
  for (const auto& field : m_fields) {
    const auto& value = fieldValue(field);
    if (!value.is_number_integer()) {
      continue;
    }

    if (field.options.empty()) {
      if (value < field.low || value > field.high) {
        return trNoop("Value outside the allowed range.");
      }
    } else if (std::ranges::none_of(field.options, [&](const auto& option) {
                 return value == option.first;
               })) {
      return trNoop("Select a valid option.");
    }
  }

  if (m_code == 102 && args.at(0).is_array()) {
    if (args.at(0).empty() || args.at(0).size() > 6) {
      return trNoop("Enter one to six choices.");
    }

    for (size_t index = 1; index <= 2 && index < args.size(); ++index) {
      if (args.at(index).is_number_integer() && args.at(index) >= static_cast<int>(args.at(0).size())) {
        return trNoop("Choice index exceeds the number of choices.");
      }
    }
  }

  if (m_code == 122 && args.size() > 1 && args.at(0) > args.at(1)) {
    return trNoop("First variable must not exceed the last.");
  }

  if (m_code == 122 && args.size() > 5 && args.at(3) == 2 && args.at(4) > args.at(5)) {
    return trNoop("Minimum must not exceed maximum.");
  }

  if (m_code == 123 || (m_code == 111 && args.size() > 1 && args.at(0) == 2)) {
    const auto& letter = args.at(m_code == 123 ? 0 : 1);
    if (letter != "A" && letter != "B" && letter != "C" && letter != "D") {
      return trNoop("Choose self switch A, B, C or D.");
    }
  }

  if (m_code == 236 && args.at(0) != "none" && args.at(0) != "rain" && args.at(0) != "storm" && args.at(0) != "snow") {
    return trNoop("Choose none, rain, storm or snow.");
  }

  if (m_code == MZ_PLUGIN &&
      (args.size() < 2 || !args.at(0).is_string() || !args.at(1).is_string() || args.at(0).get_ref<const std::string&>().empty() || args.at(1).get_ref<const std::string&>().empty())) {
    return trNoop("Enter a plugin and a command name.");
  }
  return {};
}

} // namespace editor
