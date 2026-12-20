#include "Editor/Map/EventCommandDialog.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <limits>

namespace editor {
using namespace glacier;
namespace {
using Json = nlohmann::ordered_json;
const Json defaultAudio = {{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}};
std::optional<AudioCategory> category(int code) {
  switch (code) {
  case 132:
  case 140:
  case 241:
    return AudioCategory::Bgm;
  case 245:
    return AudioCategory::Bgs;
  case 133:
  case 139:
  case 249:
    return AudioCategory::Me;
  case 250:
    return AudioCategory::Se;
  default:
    return {};
  }
}
size_t audioIndex(int code) { return code == 140 ? 1 : 0; }
struct Command {
  int code;
  const char* name;
  Json defaults;
};

// Only the parameters change when switching types. The owning event list
// manages indentation and the continuation records of multiline commands.
const Command commands[] = {
    {127, "Change Weapons", {1, 0, 0, 1, false}},
    {128, "Change Armors", {1, 0, 0, 1, false}},
    {129, "Change Party Member", {1, 0, false}},
    {134, "Change Save Access", {0}},
    {135, "Change Menu Access", {0}},
    {136, "Change Encounter", {0}},
    {137, "Change Formation Access", {0}},
    {138, "Change Window Color", Json::array({Json::array({0, 0, 0})})},
    {202, "Set Vehicle Location", {0, 0, 1, 0, 0}},
    {203, "Set Event Location", {0, 0, 0, 0, 0}},
    {204, "Scroll Map", {2, 1, 4}},
    {206, "Get on/off Vehicle", Json::array()},
    {211, "Change Transparency", {0}},
    {212, "Show Animation", {0, 1, false}},
    {213, "Show Balloon Icon", {0, 1, false}},
    {216, "Change Player Followers", {0}},
    {217, "Gather Followers", Json::array()},
    {223, "Tint Screen", {{0, 0, 0, 0}, 60, true}},
    {224, "Flash Screen", {{255, 255, 255, 170}, 60, true}},
    {225, "Shake Screen", {5, 5, 60, true}},
    {231, "Show Picture", {1, "", 0, 0, 0, 0, 100, 100, 255, 0}},
    {232, "Move Picture", {1, 0, 0, 0, 0, 0, 100, 100, 255, 0, 60, true}},
    {233, "Rotate Picture", {1, 0}},
    {234, "Tint Picture", {1, {0, 0, 0, 0}, 60, true}},
    {235, "Erase Picture", {1}},
    {236, "Set Weather Effect", {"none", 5, 60, true}},
    {261, "Play Movie", {""}},
    {281, "Change Map Display Name", {0}},
    {282, "Change Tileset", {1}},
    {283, "Change Battle Back", {"", ""}},
    {284, "Change Parallax", {"", false, false, 0, 0}},
    {302, "Shop Processing", {0, 1, 0, 0, false}},
    {303, "Name Input Processing", {1, 8}},
    {311, "Change HP", {0, 1, 0, 0, 1, false}},
    {312, "Change MP", {0, 1, 0, 0, 1}},
    {313, "Change State", {0, 1, 0, 1}},
    {314, "Recover All", {0, 1}},
    {315, "Change EXP", {0, 1, 0, 0, 1, false}},
    {316, "Change Level", {0, 1, 0, 0, 1, false}},
    {317, "Change Parameter", {0, 1, 0, 0, 0, 1}},
    {318, "Change Skill", {0, 1, 0, 1}},
    {319, "Change Equipment", {1, 1, 0}},
    {320, "Change Name", {1, ""}},
    {321, "Change Class", {1, 1, false}},
    {322, "Change Actor Images", {1, "", 0, "", 0, ""}},
    {323, "Change Vehicle Image", {0, "", 0}},
    {324, "Change Nickname", {1, ""}},
    {325, "Change Profile", {1, ""}},
    {326, "Change TP", {0, 1, 0, 0, 1}},
    {331, "Change Enemy HP", {0, 0, 0, 1, false}},
    {332, "Change Enemy MP", {0, 0, 0, 1}},
    {333, "Change Enemy State", {0, 0, 1}},
    {334, "Enemy Recover All", {0}},
    {335, "Enemy Appear", {0}},
    {336, "Enemy Transform", {0, 1}},
    {337, "Show Battle Animation", {0, 1, false}},
    {340, "Abort Battle", Json::array()},
    {342, "Change Enemy TP", {0, 0, 0, 1}},
    {101, "Show Text", {"", 0, 0, 2}},
    {401, "Text", {""}},
    {102, "Show Choices", {{"Yes", "No"}, 1, 0, 2, 0}},
    {103, "Input Number", {1, 1}},
    {104, "Select Item", {1, 1}},
    {105, "Show Scrolling Text", {2, false}},
    {405, "Scrolling Text", {""}},
    {108, "Comment", {""}},
    {111, "Conditional Branch", {0, 1, 0}},
    {112, "Loop", Json::array()},
    {113, "Break Loop", Json::array()},
    {115, "Exit Event Processing", Json::array()},
    {117, "Common Event", {1}},
    {118, "Label", {""}},
    {119, "Jump to Label", {""}},
    {121, "Control Switches", {1, 1, 0}},
    {122, "Control Variables", {1, 1, 0, 0, 0}},
    {123, "Control Self Switch", {"A", 0}},
    {124, "Control Timer", {0, 60}},
    {125, "Change Gold", {0, 0, 0}},
    {126, "Change Items", {1, 0, 0, 1}},
    {132, "Change Battle BGM", Json::array({defaultAudio})},
    {133, "Change Victory ME", Json::array({defaultAudio})},
    {139, "Change Defeat ME", Json::array({defaultAudio})},
    {140, "Change Vehicle BGM", Json::array({0, defaultAudio})},
    {201, "Transfer Player", {0, 1, 0, 0, 0, 0}},
    {205, "Set Movement Route", Json::array({-1, {{"list", Json::array({{{"code", 0}, {"parameters", Json::array()}}})}, {"repeat", false}, {"skippable", false}, {"wait", true}}})},
    {214, "Erase Event", Json::array()},
    {221, "Fadeout Screen", Json::array()},
    {222, "Fadein Screen", Json::array()},
    {230, "Wait", {60}},
    {241, "Play BGM", Json::array({defaultAudio})},
    {242, "Fadeout BGM", {10}},
    {243, "Save BGM", Json::array()},
    {244, "Resume BGM", Json::array()},
    {245, "Play BGS", Json::array({defaultAudio})},
    {246, "Fadeout BGS", {10}},
    {249, "Play ME", Json::array({defaultAudio})},
    {250, "Play SE", Json::array({defaultAudio})},
    {251, "Stop SE", Json::array()},
    {301, "Battle Processing", {0, 1, false, false}},
    {351, "Open Menu Screen", Json::array()},
    {352, "Open Save Screen", Json::array()},
    {353, "Game Over", Json::array()},
    {354, "Return to Title Screen", Json::array()},
    {355, "Script", {""}},
    {356, "Plugin Command (MV)", {""}},
    {357, "Plugin Command (MZ)", {"", "", "", Json::object()}}};

const Command* definition(int code) {
  const auto it = std::ranges::find(commands, code, &Command::code);
  return it == std::end(commands) ? nullptr : it;
}

std::string caption(int code) {
  if (const auto* command = definition(code))
    return tr(command->name);
  if (code == 408)
    return tr("Comment");
  if (code == 655)
    return tr("Script");
  return trFormat("Command {}", code);
}

bool plainText(int code) { return code == 401 || code == 405 || code == 108 || code == 408 || code == 355 || code == 655 || code == 356 || code == 118 || code == 119; }

bool supported(int code, const Json& args) {
  if (!args.is_array())
    return false;
  auto integer = [&](size_t i, int low, int high) { return i < args.size() && args[i].is_number_integer() && args[i] >= low && args[i] <= high; };
  if (plainText(code))
    return !args.empty() && args[0].is_string();
  if (code == 101)
    return args.size() >= 4 && args[0].is_string() && integer(1, 0, 7) && integer(2, 0, 2) && integer(3, 0, 2) && (args.size() == 4 || args[4].is_string());
  if (code == 121)
    return integer(0, 1, 9999) && integer(1, 1, 9999) && integer(2, 0, 1) && args[0] <= args[1];
  if (code == 230)
    return integer(0, 1, 9999);
  return false;
}
using Item = std::pair<int, const char*>;
using Options = std::vector<Item>;
const Json conditionDefaults[] = {{0, 1, 0}, {1, 1, 0, 0, 0}, {2, "A", 0},   {3, 60, 0},     {4, 1, 0},  {5, 0, 0}, {6, -1, 2},
                                  {7, 0, 0}, {8, 1},          {9, 1, false}, {10, 1, false}, {11, "ok"}, {12, ""},  {13, 0}};
const Options onOff{{0, "ON"}, {1, "OFF"}};
const Options change{{0, "Increase"}, {1, "Decrease"}};
const Options source{{0, "Constant"}, {1, "Variable"}};
const Options directions{{0, "Retain"}, {2, "Down"}, {4, "Left"}, {6, "Right"}, {8, "Up"}};

std::string lines(const Json& choices) {
  std::string result;
  for (size_t i = 0; i < choices.size(); ++i) {
    if (i)
      result += '\n';
    result += choices[i].get_ref<const std::string&>();
  }
  return result;
}
} // namespace

void EventCommandDialog::buildFields() {
  m_fields.clear();
  if (!m_command.contains("parameters") || !m_command["parameters"].is_array())
    return;
  auto& args = m_command["parameters"];
  auto field = [&](size_t index, const char* label, int low = 0, int high = 9999, Options options = {}) {
    if (index >= args.size())
      return;
    const auto& value = args[index];
    if (!value.is_number_integer() && !value.is_string() && !value.is_boolean())
      return;
    m_fields.push_back({index, label, low, high, std::move(options), {}});
  };
  auto select = [&](size_t index, const char* label, Options options) { field(index, label, 0, 0, std::move(options)); };
  auto is = [&](size_t i, int value) { return i < args.size() && args[i] == value; };
  auto quantity = [&](size_t i) {
    select(i, "Operation", change);
    select(i + 1, "Amount source", source);
    field(i + 2, is(i + 1, 1) ? "Variable ID" : "Amount", is(i + 1, 1) ? 1 : 0, is(i + 1, 1) ? 9999 : 99999999);
  };
  switch (m_code) {
  case 127:
  case 128:
    field(0, m_code == 127 ? "Weapon ID" : "Armor ID", 1);
    quantity(1);
    field(4, "Include equipment");
    break;
  case 129:
    field(0, "Actor ID", 1);
    select(1, "Operation", {{0, "Add"}, {1, "Remove"}});
    field(2, "Initialize");
    break;
  case 134:
  case 135:
  case 136:
  case 137:
  case 281:
    select(0, "Access", {{0, "Enable"}, {1, "Disable"}});
    break;
  case 138:
  case 223:
  case 224:
  case 234: {
    const size_t offset = m_code == 234 ? 1 : 0;
    if (offset)
      field(0, "Picture ID", 1, 100);
    if (args.size() > offset && args[offset].is_array()) {
      const auto& color = args[offset];
      constexpr std::array labels{"Red", "Green", "Blue", "Gray"};
      for (size_t i = 0; i < color.size() && i < 4; ++i)
        if (color[i].is_number_integer())
          m_fields.push_back({offset, i == 3 && m_code == 224 ? "Intensity" : labels[i], i == 3 || m_code == 224 ? 0 : -255, 255, {}, {}, i});
    }
    if (m_code != 138) {
      field(offset + 1, "Frames", 1, 999);
      field(offset + 2, "Wait for completion");
    }
    break;
  }
  case 202:
    select(0, "Vehicle", {{0, "Boat"}, {1, "Ship"}, {2, "Airship"}});
    select(1, "Destination", {{0, "Direct"}, {1, "Variables"}});
    field(2, is(1, 1) ? "Map variable ID" : "Map ID", 1);
    field(3, is(1, 1) ? "X variable ID" : "X", is(1, 1) ? 1 : 0);
    field(4, is(1, 1) ? "Y variable ID" : "Y", is(1, 1) ? 1 : 0);
    break;
  case 203:
    field(0, "Event ID (0 this event)");
    select(1, "Destination", {{0, "Direct"}, {1, "Variables"}, {2, "Exchange"}});
    field(2, is(1, 2) ? "Exchange with event" : is(1, 1) ? "X variable ID" : "X", is(1, 1) ? 1 : 0);
    if (!is(1, 2))
      field(3, is(1, 1) ? "Y variable ID" : "Y", is(1, 1) ? 1 : 0);
    select(4, "Direction", directions);
    break;
  case 204:
    select(0, "Direction", {{2, "Down"}, {4, "Left"}, {6, "Right"}, {8, "Up"}});
    field(1, "Distance", 1, 100);
    field(2, "Speed", 1, 6);
    field(3, "Wait for completion");
    break;
  case 211:
  case 216:
    select(0, "State", onOff);
    break;
  case 212:
  case 213:
    field(0, "Character ID", -1);
    field(1, m_code == 212 ? "Animation ID" : "Balloon ID", 1);
    field(2, "Wait for completion");
    break;
  case 225:
    field(0, "Power", 1, 9);
    field(1, "Speed", 1, 9);
    field(2, "Frames", 1, 999);
    field(3, "Wait for completion");
    break;
  case 231:
  case 232:
    field(0, "Picture ID", 1, 100);
    if (m_code == 231)
      field(1, "Picture name");
    select(2, "Origin", {{0, "Upper left"}, {1, "Center"}});
    select(3, "Position", {{0, "Direct"}, {1, "Variables"}});
    field(4, is(3, 1) ? "X variable ID" : "X", is(3, 1) ? 1 : -9999);
    field(5, is(3, 1) ? "Y variable ID" : "Y", is(3, 1) ? 1 : -9999);
    field(6, "Width (%)", -2000, 2000);
    field(7, "Height (%)", -2000, 2000);
    field(8, "Opacity", 0, 255);
    select(9, "Blend mode", {{0, "Normal"}, {1, "Additive"}, {2, "Multiply"}, {3, "Screen"}});
    if (m_code == 232) {
      field(10, "Frames", 1, 999);
      field(11, "Wait for completion");
      select(12, "Easing", {{0, "Linear"}, {1, "Slow start"}, {2, "Slow end"}, {3, "Slow start and end"}});
    }
    break;
  case 233:
  case 235:
    field(0, "Picture ID", 1, 100);
    if (m_code == 233)
      field(1, "Speed", -90, 90);
    break;
  case 236:
    field(0, "Weather (none, rain, storm, snow)");
    field(1, "Power", 0, 9);
    field(2, "Frames", 1, 999);
    field(3, "Wait for completion");
    break;
  case 261:
    field(0, "Movie name");
    break;
  case 282:
    field(0, "Tileset ID", 1);
    break;
  case 283:
    field(0, "Floor image");
    field(1, "Wall image");
    break;
  case 284:
    field(0, "Parallax name");
    field(1, "Loop horizontally");
    field(2, "Loop vertically");
    field(3, "Horizontal speed", -32, 32);
    field(4, "Vertical speed", -32, 32);
    break;
  case 302:
    select(0, "Type", {{0, "Item"}, {1, "Weapon"}, {2, "Armor"}});
    field(1, "Product ID", 1);
    select(2, "Price", {{0, "Standard"}, {1, "Custom"}});
    if (is(2, 1))
      field(3, "Amount", 0, 99999999);
    field(4, "Purchase only");
    break;
  case 303:
    field(0, "Actor ID", 1);
    field(1, "Maximum characters", 1, 16);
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
    select(0, "Actor", {{0, "Direct"}, {1, "Variable"}});
    field(1, is(0, 1) ? "Variable ID" : "Actor ID (0 entire party)", is(0, 1) ? 1 : 0);
    if (m_code == 313 || m_code == 318) {
      select(2, "Operation", {{0, "Add"}, {1, "Remove"}});
      field(3, m_code == 313 ? "State ID" : "Skill ID", 1);
    } else if (m_code == 317) {
      select(2, "Parameter", {{0, "Max HP"}, {1, "Max MP"}, {2, "Attack"}, {3, "Defense"}, {4, "Magic attack"}, {5, "Magic defense"}, {6, "Agility"}, {7, "Luck"}});
      quantity(3);
    } else if (m_code != 314) {
      quantity(2);
      if (m_code == 311)
        field(5, "Allow knockout");
      if (m_code == 315 || m_code == 316)
        field(5, "Show level up");
    }
    break;
  case 319:
    field(0, "Actor ID", 1);
    field(1, "Equipment type", 1);
    field(2, "Equipment ID (0 none)");
    break;
  case 320:
  case 324:
  case 325:
    field(0, "Actor ID", 1);
    field(1, m_code == 320 ? "Name" : m_code == 324 ? "Nickname" : "Profile");
    break;
  case 321:
    field(0, "Actor ID", 1);
    field(1, "Class ID", 1);
    field(2, "Keep level");
    break;
  case 322:
    field(0, "Actor ID", 1);
    field(1, "Character sheet");
    field(2, "Character index", 0, 7);
    field(3, "Face sheet");
    field(4, "Face index", 0, 7);
    field(5, "Battler image");
    break;
  case 323:
    select(0, "Vehicle", {{0, "Boat"}, {1, "Ship"}, {2, "Airship"}});
    field(1, "Character sheet");
    field(2, "Character index", 0, 7);
    break;
  case 331:
  case 332:
  case 333:
  case 334:
  case 335:
  case 336:
  case 337:
  case 342:
    field(0, "Enemy index", m_code == 335 || m_code == 336 ? 0 : -1, 7);
    if (m_code == 331 || m_code == 332 || m_code == 342)
      quantity(1);
    if (m_code == 331)
      field(4, "Allow knockout");
    if (m_code == 333) {
      select(1, "Operation", {{0, "Add"}, {1, "Remove"}});
      field(2, "State ID", 1);
    }
    if (m_code == 336)
      field(1, "Enemy ID", 1);
    if (m_code == 337) {
      field(1, "Animation ID", 1);
      field(2, "All enemies");
    }
    break;
  case 102:
    if (!args.empty() && args[0].is_array() && std::ranges::all_of(args[0], [](const Json& item) { return item.is_string(); }))
      m_fields.push_back({0, "Choices (one per line)", 0, 0, {}, {}});
    field(1, "Cancel choice", -2, 5);
    field(2, "Default choice", -1, 5);
    select(3, "Position", {{0, "Left"}, {1, "Middle"}, {2, "Right"}});
    select(4, "Background", {{0, "Window"}, {1, "Dim"}, {2, "Transparent"}});
    break;
  case 103:
    field(0, "Variable ID", 1);
    field(1, "Digits", 1, 8);
    break;
  case 104:
    field(0, "Variable ID", 1);
    select(1, "Item type", {{1, "Regular Item"}, {2, "Key Item"}, {3, "Hidden Item A"}, {4, "Hidden Item B"}});
    break;
  case 105:
    field(0, "Speed", 1, 8);
    field(1, "Disable fast-forward");
    break;
  case 111: {
    static constexpr std::array labels{"Switch", "Variable", "Self Switch", "Timer", "Actor", "Enemy", "Character", "Gold", "Item", "Weapon", "Armor", "Button", "Script", "Vehicle"};
    if (args.empty() || !args[0].is_number_integer() || args[0] < 0 || args[0] >= labels.size())
      break;
    Options conditions;
    for (size_t i = 0; i < labels.size(); ++i)
      conditions.emplace_back(int(i), labels[i]);
    select(0, "Condition", std::move(conditions));
    const int type = args[0].get<int>();
    if (type == 0) {
      field(1, "Switch ID", 1);
      select(2, "State", onOff);
    } else if (type == 1) {
      field(1, "Variable ID", 1);
      select(2, "Compare with", source);
      field(3, is(2, 1) ? "Variable ID" : "Value", is(2, 1) ? 1 : -99999999, is(2, 1) ? 9999 : 99999999);
      select(4, "Comparison", {{0, "="}, {1, "≥"}, {2, "≤"}, {3, ">"}, {4, "<"}, {5, "≠"}});
    } else if (type == 2) {
      field(1, "Self switch (A–D)");
      select(2, "State", onOff);
    } else if (type == 3) {
      field(1, "Seconds", 0, 5999);
      select(2, "Comparison", {{0, "At least"}, {1, "At most"}});
    } else if (type == 4 || type == 5) {
      field(1, type == 4 ? "Actor ID" : "Enemy index", type == 4 ? 1 : 0, type == 4 ? 9999 : 7);
      if (type == 4)
        select(2, "Test", {{0, "In party"}, {1, "Name"}, {2, "Class"}, {3, "Skill"}, {4, "Weapon"}, {5, "Armor"}, {6, "State"}});
      else
        select(2, "Test", {{0, "Appeared"}, {1, "State"}});
      if (!is(2, 0))
        field(3, type == 4 && is(2, 1) ? "Name" : "Condition ID", 1);
    } else if (type == 13) {
      select(1, "Vehicle", {{0, "Boat"}, {1, "Ship"}, {2, "Airship"}});
    } else if (type == 6) {
      field(1, "Character ID", -1);
      select(2, "Facing", directions);
    } else if (type == 7) {
      field(1, "Gold", 0, 99999999);
      select(2, "Comparison", {{0, "At least"}, {1, "At most"}, {2, "Less than"}});
    } else {
      field(1, labels[type], type == 8 || type == 9 || type == 10 ? 1 : 0);
      if (type == 9 || type == 10)
        field(2, "Include equipment");
      if (type == 11)
        select(2, "Button state", {{0, "Pressed"}, {1, "Triggered"}, {2, "Repeated"}});
    }
    break;
  }
  case 117:
    field(0, "Common event ID", 1);
    break;
  case 122:
    field(0, "First variable", 1);
    field(1, "Last variable", 1);
    select(2, "Operation", {{0, "Set"}, {1, "Add"}, {2, "Subtract"}, {3, "Multiply"}, {4, "Divide"}, {5, "Modulo"}});
    if (is(3, 0) || is(3, 1))
      select(3, "Operand", source);
    if (is(3, 2)) {
      field(4, "Minimum", -99999999, 99999999);
      field(5, "Maximum", -99999999, 99999999);
    } else if (is(3, 3)) {
      field(5, "Data ID");
      field(6, "Property");
    } else
      field(4, is(3, 1) ? "Variable ID" : is(3, 4) ? "Script" : "Value", is(3, 1) ? 1 : -99999999, is(3, 1) ? 9999 : 99999999);
    break;
  case 123:
    field(0, "Self switch (A–D)");
    select(1, "State", onOff);
    break;
  case 124:
    select(0, "Timer", {{0, "Start"}, {1, "Stop"}});
    if (is(0, 0))
      field(1, "Seconds", 0, 5999);
    break;
  case 125:
    quantity(0);
    break;
  case 126:
    field(0, "Item ID", 1);
    quantity(1);
    break;
  case 140:
    select(0, "Vehicle", {{0, "Boat"}, {1, "Ship"}, {2, "Airship"}});
    break;
  case 201:
    select(0, "Destination", {{0, "Direct"}, {1, "Variables"}});
    field(1, is(0, 1) ? "Map variable ID" : "Map ID", 1);
    field(2, is(0, 1) ? "X variable ID" : "X", is(0, 1) ? 1 : 0);
    field(3, is(0, 1) ? "Y variable ID" : "Y", is(0, 1) ? 1 : 0);
    select(4, "Direction", directions);
    select(5, "Fade", {{0, "Black"}, {1, "White"}, {2, "None"}});
    break;
  case 205:
    field(0, "Target (−1 player, 0 this event)", -1);
    break;
  case 242:
  case 246:
    field(0, "Seconds", 1, 60);
    break;
  case 301:
    select(0, "Encounter", {{0, "Direct"}, {1, "Variable"}, {2, "Random encounter"}});
    if (!is(0, 2))
      field(1, is(0, 1) ? "Variable ID" : "Troop ID", 1);
    field(2, "Allow escape");
    field(3, "Allow defeat");
    break;
  case 357:
    field(0, "Plugin");
    field(1, "Command");
    field(2, "Display name");
    if (args.size() > 3 && args[3].is_object())
      for (const auto& [key, value] : args[3].items())
        if (value.is_string())
          m_fields.push_back({3, key, 0, 0, {}, key});
    break;
  }
}

Json& EventCommandDialog::fieldValue(const Field& field) {
  auto& value = m_command["parameters"][field.index];
  if (field.component)
    return value[*field.component];
  return field.key ? value[*field.key] : value;
}

void EventCommandDialog::updateFields() {
  for (size_t i = 0; i < m_fields.size(); ++i) {
    const auto& field = m_fields[i];
    const auto& value = fieldValue(field);
    auto label = field.key ? field.label : tr(field.label);
    std::string text;
    if (value.is_string())
      text = value.get<std::string>();
    else if (value.is_array())
      text = lines(value);
    else if (value.is_boolean())
      text = value == true ? tr("Yes") : tr("No");
    else if (value.is_number_integer()) {
      text = std::to_string(value.get<int64_t>());
      for (const auto& [id, name] : field.options)
        if (value == id)
          text = tr(name);
    }
    std::ranges::replace(text, '\n', ' ');
    m_table->setCellText(int(i), 0, label);
    m_table->setCellText(int(i), 1, text);
  }
}

void EventCommandDialog::selectField(int row) {
  const bool previous = m_loading;
  m_loading = true;
  m_options->setVisible(false);
  m_body->setVisible(false);
  m_bodyLabel->setVisible(false);
  if (row >= 0 && size_t(row) < m_fields.size()) {
    const auto& field = m_fields[row];
    const auto& value = fieldValue(field);
    m_bodyLabel->setVisible(true);
    auto label = field.key ? field.label : tr(field.label);
    if (value.is_number_integer() && field.options.empty())
      label += std::format("  ({} – {})", field.low, field.high);
    m_bodyLabel->setText(label);
    if (!field.options.empty() || value.is_boolean()) {
      m_options->clear();
      m_options->setVisible(true);
      if (value.is_boolean()) {
        m_options->addItem(tr("No"));
        m_options->addItem(tr("Yes"));
        m_options->setCurrentRow(value == true ? 1 : 0);
      } else {
        for (const auto& [id, label] : field.options) {
          m_options->addItem(tr(label));
          if (value == id)
            m_options->setCurrentRow(m_options->count() - 1);
        }
      }
    } else {
      m_body->setVisible(true);
      if (value.is_array())
        m_body->setText(lines(value));
      else if (value.is_string())
        m_body->setText(value.get<std::string>());
      else
        m_body->setText(std::to_string(value.get<int64_t>()));
    }
  }
  m_loading = previous;
}

void EventCommandDialog::validateFields() {
  m_valid = true;
  m_error = "";
  auto fail = [&](const char* message) {
    m_valid = false;
    m_error = message;
  };
  if (m_fields.empty())
    return;
  const auto& args = m_command["parameters"];
  for (const auto& field : m_fields) {
    const auto& value = fieldValue(field);
    if (!value.is_number_integer())
      continue;
    if (field.options.empty()) {
      if (value < field.low || value > field.high)
        fail("Value outside the allowed range.");
    } else if (std::ranges::none_of(field.options, [&](const auto& option) { return value == option.first; }))
      fail("Select a valid option.");
  }
  if (m_code == 102 && args[0].is_array()) {
    if (args[0].empty() || args[0].size() > 6)
      fail("Enter one to six choices.");
    else
      for (size_t i = 1; i <= 2 && i < args.size(); ++i)
        if (args[i].is_number_integer() && args[i] >= int(args[0].size()))
          fail("Choice index exceeds the number of choices.");
  }
  if (m_code == 122 && args.size() > 1 && args[0] > args[1])
    fail("First variable must not exceed the last.");
  if (m_code == 122 && args.size() > 5 && args[3] == 2 && args[4] > args[5])
    fail("Minimum must not exceed maximum.");
  if (m_code == 123 || (m_code == 111 && args.size() > 1 && args[0] == 2)) {
    const auto& letter = args[m_code == 123 ? 0 : 1];
    if (letter != "A" && letter != "B" && letter != "C" && letter != "D")
      fail("Choose self switch A, B, C or D.");
  }
  if (m_code == 236 && args[0] != "none" && args[0] != "rain" && args[0] != "storm" && args[0] != "snow")
    fail("Choose none, rain, storm or snow.");
  if (m_code == 357 && args.size() > 1 && (args[0] == "" || args[1] == ""))
    fail("Enter a plugin and a command name.");
}

EventCommandDialog::EventCommandDialog()
: Dialog("Event Command")
, m_window([](int code) {
  const auto* item = definition(code);
  return caption(code) + (item && !item->defaults.empty() ? "…" : "");
}) {
  setOpen(false);
  m_change = emplaceChild<PushButton>();
  m_change->setObjectName("changeCommand");
  m_change->clicked.connect([this] { m_window.open(m_mz, m_code); });
  m_window.accepted.connect([this] { choose(m_window.selection()); });
  m_window.rejected.connect([this] {
    if (m_initial)
      reject();
  });
  m_heading = emplaceChild<Label>();
  m_chooseAudio = emplaceChild<EllipsisButton>();
  m_chooseAudio->setObjectName("chooseAudio");
  m_chooseAudio->clicked.connect([this] {
    if (auto type = category(m_code); type && m_chooseAudio->isEnabled())
      m_picker.open(*type, m_command["parameters"][audioIndex(m_code)]);
  });
  m_picker.accepted.connect([this] {
    m_command["parameters"][audioIndex(m_code)] = m_picker.audio();
    populate();
  });
  finished.connect([this](DialogCode) {
    m_window.setOpen(false);
    if (m_picker.isOpen())
      m_picker.reject();
    if (m_route.isOpen())
      m_route.reject();
  });
  m_editRoute = emplaceChild<PushButton>();
  m_editRoute->setObjectName("editRoute");
  m_editRoute->clicked.connect([this] {
    if (m_editRoute->isVisible())
      m_route.open(m_command["parameters"][1]);
  });
  m_route.accepted.connect([this] { m_command["parameters"][1] = m_route.route(); });
  m_table = emplaceChild<TableView>();
  m_table->setObjectName("fields");
  m_table->setHeaders({"", ""});
  m_table->setHeaderVisible(false);
  m_table->rowSelected.connect([this](int row) {
    if (!m_loading)
      selectField(row);
  });
  m_options = emplaceChild<ListWidget>();
  m_options->setObjectName("options");
  m_options->rowSelected.connect([this](int option) {
    const int row = m_table->selectedRow();
    if (m_loading || row < 0 || option < 0 || size_t(row) >= m_fields.size())
      return;
    auto& field = m_fields[row];
    auto& value = fieldValue(field);
    if (m_code == 111 && field.index == 0 && size_t(option) < field.options.size()) {
      auto& args = m_command["parameters"];
      m_conditions[value.get<int>()] = args;
      const int next = field.options[option].first;
      const auto it = m_conditions.find(next);
      args = it != m_conditions.end() ? it->second : conditionDefaults[next];
    } else if (value.is_boolean())
      value = option == 1;
    else if (size_t(option) < field.options.size())
      value = field.options[option].first;
    if (m_code == 111 && field.index == 2) {
      auto& args = m_command["parameters"];
      if ((args[0] == 4 || args[0] == 5) && args[2] != 0) {
        const bool name = args[0] == 4 && args[2] == 1;
        if (args.size() < 4 || args[3].is_string() != name)
          args[3] = name ? Json("") : Json(1);
      }
    }
    if (m_code == 124 && value == 0 && m_command["parameters"].size() == 1)
      m_command["parameters"].push_back(60);
    m_loading = true;
    buildFields();
    m_table->clearRows();
    for (size_t i = 0; i < m_fields.size(); ++i)
      m_table->addRow({"", ""});
    m_table->setSelectedRow(row);
    m_loading = false;
    updateFields();
    validateFields();
    validate();
  });
  m_bodyLabel = emplaceChild<Label>();
  m_body = emplaceChild<ScriptEditor>();
  m_body->setObjectName("parameters");
  m_body->textChanged.connect([this](std::string_view text) {
    if (!m_loading)
      edit(text);
  });
  m_speakerLabel = emplaceChild<Label>();
  m_speaker = emplaceChild<ScriptEditor>();
  m_speaker->setObjectName("speaker");
  m_speaker->textChanged.connect([this](std::string_view text) {
    if (!m_loading && m_mode == Mode::Message)
      m_command["parameters"][4] = std::string(text);
  });
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_numberLabels[i] = emplaceChild<Label>();
    m_numbers[i] = emplaceChild<SpinBox>();
    m_numbers[i]->setObjectName(std::format("number{}", i));
    m_numbers[i]->valueChanged.connect([this, i](int value) {
      if (m_loading)
        return;
      auto& args = m_command["parameters"];
      args[i + (m_mode == Mode::Message ? 1 : 0)] = value;
      if (m_mode == Mode::Switches && i == 0 && m_numbers[1]->value() < value)
        m_numbers[1]->setValue(value);
      m_valid = supported(m_code, args);
      validate();
    });
  }
  m_on = emplaceChild<CheckBox>();
  m_on->setObjectName("switchOn");
  m_on->toggled.connect([this](bool on) {
    if (!m_loading && m_mode == Mode::Switches)
      m_command["parameters"][2] = on ? 0 : 1;
  });
  m_status = emplaceChild<Label>();
  m_buttons[0] = emplaceChild<PushButton>();
  m_buttons[1] = emplaceChild<PushButton>();
  m_buttons[0]->clicked.connect([this] {
    if (m_valid)
      accept();
  });
  m_buttons[1]->clicked.connect([this] { reject(); });
  m_translationChange = translations().changed.connectScoped([this] { translate(); });
}

void EventCommandDialog::open(const Json& command) {
  if (m_picker.isOpen())
    m_picker.reject();
  if (m_route.isOpen())
    m_route.reject();
  m_command = command.is_object() ? command : Json::object();
  auto code = m_command.find("code");
  m_code = code != m_command.end() && code->is_number_integer() && *code > 0 && *code <= std::numeric_limits<int>::max() ? code->get<int>() : -1;
  m_initial = code == m_command.end() || *code == 0;
  m_drafts.clear();
  m_conditions.clear();
  m_window.setOpen(false);
  setOpen(true);
  if (m_initial) {
    if (!m_command.contains("indent"))
      m_command["indent"] = 0;
    m_window.open(m_mz);
    return;
  }
  populate();
}

void EventCommandDialog::choose(int code) {
  const auto* command = definition(code);
  if (!command)
    return;
  if (!m_initial && code == m_code)
    return;
  if (!m_initial)
    m_drafts[m_code] = m_command;
  m_initial = false;
  m_code = code;
  if (const auto it = m_drafts.find(code); it != m_drafts.end())
    m_command = it->second;
  else {
    m_command["code"] = code;
    m_command["parameters"] = command->defaults;
    if (m_mz && code == 232)
      m_command["parameters"].push_back(0);
    if (m_mz && code == 204)
      m_command["parameters"].push_back(false);
  }
  if (command->defaults.empty())
    accept();
  else
    populate();
}

void EventCommandDialog::populate() {
  m_loading = true;
  const Json args = m_command.contains("parameters") ? m_command.at("parameters") : Json::array();
  const bool available = supported(m_code, args);
  m_mode = !available ? Mode::Fields : m_code == 101 ? Mode::Message : m_code == 121 ? Mode::Switches : m_code == 230 ? Mode::Wait : Mode::Text;
  const bool message = m_mode == Mode::Message;
  const bool switches = m_mode == Mode::Switches;
  m_fields.clear();
  m_table->setEnabled(true);
  m_options->setVisible(false);
  m_table->clearRows();
  if (!available)
    buildFields();
  m_table->setVisible(!m_fields.empty());
  for (size_t i = 0; i < m_fields.size(); ++i)
    m_table->addRow({"", ""});
  m_editRoute->setVisible(m_code == 205 && args.is_array() && args.size() > 1 && args[1].is_object());
  m_body->setVisible(message || m_mode == Mode::Text);
  m_bodyLabel->setVisible(m_body->isVisible());
  if (m_body->isVisible())
    m_body->setText(args[0].get<std::string>());
  const bool speaker = message && (m_mz || args.size() > 4);
  m_speaker->setVisible(speaker);
  m_speakerLabel->setVisible(speaker);
  m_speaker->setText(message && args.size() > 4 ? args[4].get<std::string>() : "");
  const size_t count = message ? 3 : switches ? 2 : m_mode == Mode::Wait ? 1 : 0;
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_numbers[i]->setVisible(i < count);
    m_numberLabels[i]->setVisible(i < count);
    if (i < count) {
      m_numbers[i]->setRange(message ? 0 : 1, message ? (i ? 2 : 7) : 9999);
      m_numbers[i]->setValue(args[i + (message ? 1 : 0)].get<int>());
    }
  }
  m_on->setVisible(switches);
  m_on->setChecked(switches && args[2] == 0);
  m_valid = true;
  if (m_mode == Mode::Fields) {
    m_table->setSelectedRow(0);
    selectField(m_table->selectedRow());
    validateFields();
  }
  m_loading = false;
  translate();
  for (const auto& child : children())
    if (auto* widget = dynamic_cast<Widget*>(child.get()))
      widget->setFocused(false);
  if (m_mode == Mode::Fields && !m_fields.empty())
    m_table->setFocused(true);
  else if (m_body->isVisible())
    m_body->setFocused(true);
  else if (m_numbers[0]->isVisible())
    m_numbers[0]->setFocused(true);
  else if (m_chooseAudio->isVisible())
    m_chooseAudio->setFocused(true);
}

void EventCommandDialog::edit(std::string_view text) {
  if (m_mode == Mode::Fields) {
    const int row = m_table->selectedRow();
    if (row < 0 || size_t(row) >= m_fields.size())
      return;
    const auto& field = m_fields[row];
    auto& value = fieldValue(field);
    if (value.is_string())
      value = std::string(text);
    else if (value.is_array()) {
      Json choices = Json::array();
      while (true) {
        const auto newline = text.find('\n');
        choices.push_back(std::string(text.substr(0, newline)));
        if (newline == std::string_view::npos)
          break;
        text.remove_prefix(newline + 1);
      }
      value = std::move(choices);
    } else {
      int number{};
      const char* end = text.data() + text.size();
      const auto [ptr, error] = std::from_chars(text.data(), end, number);
      if (error != std::errc{} || ptr != end || number < field.low || number > field.high) {
        m_valid = false;
        m_error = "Enter a whole number in the allowed range.";
        m_table->setEnabled(false);
        validate();
        return;
      }
      value = number;
      m_table->setEnabled(true);
    }
    updateFields();
    validateFields();
  } else {
    m_command["parameters"][0] = std::string(text);
  }
  validate();
}

void EventCommandDialog::translate() {
  if (m_initial)
    return;
  setTitle(tr("Event Command"));
  m_change->setText(tr("Change Command…"));
  m_heading->setText(std::format("{}   {}", m_code, caption(m_code)));
  m_chooseAudio->setText(tr("Choose Audio"));
  m_editRoute->setText(tr("Edit Route…"));
  if (m_mode == Mode::Fields) {
    updateFields();
    const auto row = m_table->selectedRow();
    if (row >= 0) {
      const auto& field = m_fields[row];
      auto label = field.key ? field.label : tr(field.label);
      if (fieldValue(field).is_number_integer() && field.options.empty())
        label += std::format("  ({} – {})", field.low, field.high);
      m_bodyLabel->setText(label);
      if (m_options->isVisible())
        selectField(row);
    }
  } else
    m_bodyLabel->setText(m_mode == Mode::Message ? tr("Face image name") : caption(m_code));
  m_speakerLabel->setText(tr("Speaker name (MZ)"));
  m_on->setText(tr("Turn switches ON"));
  constexpr std::array message{"Face index", "Background", "Position"};
  constexpr std::array switches{"First switch", "Last switch"};
  for (size_t i = 0; i < m_numberLabels.size(); ++i)
    if (m_numberLabels[i]->isVisible())
      m_numberLabels[i]->setText(tr(m_mode == Mode::Message ? message[i] : m_mode == Mode::Switches ? switches[i] : "Frames"));
  m_buttons[0]->setText(tr("OK"));
  m_buttons[1]->setText(tr("Cancel"));
  validate();
}

void EventCommandDialog::validate() {
  m_buttons[0]->setEnabled(m_valid);
  m_change->setEnabled(m_mode == Mode::Fields ? m_table->isEnabled() : m_valid);

  const auto args = m_command.find("parameters");
  const auto index = audioIndex(m_code);
  m_chooseAudio->setVisible(category(m_code).has_value());
  m_chooseAudio->setEnabled(m_chooseAudio->isVisible() && m_valid && args != m_command.end() && args->is_array() && args->size() > index && (*args)[index].is_object());
  std::string hint;
  if (!m_valid)
    hint = m_mode == Mode::Switches ? "Last switch must be at least the first." : m_error;
  else if (m_mode == Mode::Message)
    hint = "Enter dialogue in the following Text command.";
  else if (m_mode == Mode::Wait)
    hint = "60 frames = 1 second";
  else if (m_mode == Mode::Text)
    hint = "Enter starts a new line.";
  if (m_mode == Mode::Message) {
    constexpr std::array backgrounds{"Window", "Dim", "Transparent"};
    constexpr std::array positions{"Top", "Middle", "Bottom"};
    m_numberLabels[1]->setText(tr("Background") + " · " + tr(backgrounds[m_numbers[1]->value()]));
    m_numberLabels[2]->setText(tr("Position") + " · " + tr(positions[m_numbers[2]->value()]));
  }
  if (m_mode == Mode::Fields && m_valid) {
    if (m_chooseAudio->isEnabled()) {
      const auto& audio = (*args)[index];
      const auto name = audio.find("name");
      m_status->setText(tr("Choose Audio"));
      m_chooseAudio->setText(name != audio.end() && name->is_string() && !name->get_ref<const std::string&>().empty() ? name->get<std::string>() : tr("(None)"));
      return;
    }
    if (m_fields.empty())
      hint = definition(m_code) && definition(m_code)->defaults.empty() ? "No settings are required." : "Unsupported settings are preserved.";
    if (m_code == 102)
      hint = "Choices start at 0. Use −1 for none and −2 for a cancel branch.";
  }
  m_status->setText(hint.empty() ? std::string{} : tr(hint));
}

void EventCommandDialog::handle(const render::InputEvent& event, Rect viewport) {
  if (!isOpen())
    return;
  if (m_window.isOpen()) {
    m_window.handle(event, viewport);
    return;
  }
  if (m_route.isOpen()) {
    m_route.handle(event, viewport);
    return;
  }
  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }
  using enum render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (handleMove(event, viewport))
    return;
  const Vec2 point{event.x, event.y};
  if (event.type == MouseWheel && (m_table->handleWheel(event.y, m_pointer) || m_options->handleWheel(event.y, m_pointer)))
    return;
  FocusChain focus(*this);
  if (event.type == MouseMove) {
    m_pointer = point;
    m_table->handleMouseMove(point);
    m_options->handleMouseMove(point);
    for (auto* spin : m_numbers)
      spin->handleMouseMove(point);
    for (auto* item : focus.tabStops())
      item->setHovered(item->geometry().contains(point));
  }
  if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    if (auto* button = dynamic_cast<AbstractButton*>(focus.current())) {
      button->click();
      return;
    }
    if (auto* spin = dynamic_cast<SpinBox*>(focus.current())) {
      spin->handleClick(point);
      return;
    }
    if (auto* table = dynamic_cast<TableView*>(focus.current())) {
      table->handleClick(point);
      return;
    }
  }
  if (auto* input = dynamic_cast<ScriptEditor*>(focus.current()); input && event.type != KeyTab) {
    if ((m_mode == Mode::Message || (m_mode == Mode::Fields && m_table->selectedRow() >= 0 && fieldValue(m_fields[m_table->selectedRow()]).is_number_integer())) && event.type == KeyEnter) {
      focus.handleEvent({.type = KeyTab});
      return;
    }
    if (input->handleEvent(event))
      return;
  }
  if (event.type != MouseDown && focus.handleEvent(event))
    return;
  if (event.type == KeyEnter && m_valid)
    accept();
}

void EventCommandDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  if (m_window.isOpen()) {
    m_window.render(renderer, theme);
    return;
  }
  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport, {520, 520});
  const auto area = contentsRect().inset(Margins::uniform(14));
  const float x = area.x;
  const float width = area.right() - x;
  const float y = area.y + 30;
  const float bottom = area.bottom() - 48;
  m_heading->setGeometry({x, area.y, width - (m_chooseAudio->isVisible() ? 154 : 112), 24});
  m_chooseAudio->setGeometry({area.right() - 148, area.y, 148, 28});
  m_editRoute->setGeometry({area.right() - 110, area.y, 110, 26});
  const bool message = m_mode == Mode::Message;
  m_bodyLabel->setGeometry({x, y, width, 24});
  m_body->setGeometry({x, y + 26, width, message ? 38.f : util::max(32.f, bottom - y - 62)});
  if (m_mode == Mode::Fields) {
    const float tableHeight = util::min(util::max(60.f, float(m_fields.size()) * 22 + 8), (bottom - y) * .5f);
    m_table->setGeometry({x, y, width, tableHeight});
    m_bodyLabel->setGeometry({x, y + tableHeight + 6, width, 24});
    const Rect editor{x, y + tableHeight + 34, width, util::max(32.f, bottom - y - tableHeight - 68)};
    m_body->setGeometry(editor);
    m_options->setGeometry(editor);
  }
  m_speakerLabel->setGeometry({x, y + 74, width, 24});
  m_speaker->setGeometry({x, y + 100, width, 38});
  const float row = message ? y + (m_speaker->isVisible() ? 154 : 78) : y + 10;
  for (size_t i = 0; i < m_numbers.size(); ++i) {
    m_numberLabels[i]->setGeometry({x, row + i * 40, width * .5f, 30});
    m_numbers[i]->setGeometry({x + width * .5f, row + i * 40, width * .5f, 30});
  }
  m_on->setGeometry({x, y + 100, width, 28});
  m_status->setGeometry({x, bottom - 28, width, 26});
  const auto changeWidth = util::min(area.width * .45f, m_change->sizeHint().width);
  m_change->setGeometry({x, area.bottom() - 32, changeWidth, 30});
  m_footer.layout({x + changeWidth + 6, area.bottom() - 34, width - changeWidth - 6, 34}, m_buttons);
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
  m_picker.render(renderer, theme);
  m_route.render(renderer, theme);
}
} // namespace editor
