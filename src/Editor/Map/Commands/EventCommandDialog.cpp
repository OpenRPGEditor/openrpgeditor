#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Database/EventCode.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/ConditionalForm.hpp"
#include "Editor/Map/Commands/EventCommandDialog.ui.hpp"
#include "Editor/Map/Commands/EventCommandField.ui.hpp"
#include "Editor/Map/Commands/MessageInputForm.hpp"
#include "Editor/Map/Commands/PluginCommandDialog.hpp"
#include "Editor/Map/Commands/ShowTextForm.hpp"
#include "Editor/Map/Commands/VariableOperandForm.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "Editor/Scripting/Preview/ScriptPreviewDialog.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/util/Math.hpp"
#include <cstddef>
#include <tuple>
#include <utility>

#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <limits>
#include <memory>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
constexpr int MV_PLUGIN = std::to_underlying(EventCode::Plugin_Command_del_MV);
constexpr int MZ_PLUGIN = std::to_underlying(EventCode::Plugin_Command_del_MZ);
constexpr float SELECTOR_HEADER = 36.F;
constexpr float MV_SELECTOR_WIDTH = 280.F;
constexpr float MZ_SELECTOR_WIDTH = 440.F;

const Json DEFAULT_AUDIO = {{"name", ""}, {"volume", 90}, {"pitch", 100}, {"pan", 0}};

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

size_t audioIndex(int code) {
  return code == 140 ? 1 : 0;
}

struct Command {
  int code;
  const char* name;
  Json defaults;
};

// Only the parameters change when switching types. The owning event list
// manages indentation and the continuation records of multiline commands.
const Command COMMANDS[] = {
    {127, trNoop("Change Weapons"), {1, 0, 0, 1, false}},
    {128, trNoop("Change Armors"), {1, 0, 0, 1, false}},
    {129, trNoop("Change Party Member"), {1, 0, false}},
    {134, trNoop("Change Save Access"), {0}},
    {135, trNoop("Change Menu Access"), {0}},
    {136, trNoop("Change Encounter"), {0}},
    {137, trNoop("Change Formation Access"), {0}},
    {138, trNoop("Change Window Color"), Json::array({Json::array({0, 0, 0})})},
    {202, trNoop("Set Vehicle Location"), {0, 0, 1, 0, 0}},
    {203, trNoop("Set Event Location"), {0, 0, 0, 0, 0}},
    {204, trNoop("Scroll Map"), {2, 1, 4}},
    {206, trNoop("Get on/off Vehicle"), Json::array()},
    {211, trNoop("Change Transparency"), {0}},
    {212, trNoop("Show Animation"), {0, 1, false}},
    {213, trNoop("Show Balloon Icon"), {0, 1, false}},
    {216, trNoop("Change Player Followers"), {0}},
    {217, trNoop("Gather Followers"), Json::array()},
    {223, trNoop("Tint Screen"), {{0, 0, 0, 0}, 60, true}},
    {224, trNoop("Flash Screen"), {{255, 255, 255, 170}, 60, true}},
    {225, trNoop("Shake Screen"), {5, 5, 60, true}},
    {231, trNoop("Show Picture"), {1, "", 0, 0, 0, 0, 100, 100, 255, 0}},
    {232, trNoop("Move Picture"), {1, 0, 0, 0, 0, 0, 100, 100, 255, 0, 60, true}},
    {233, trNoop("Rotate Picture"), {1, 0}},
    {234, trNoop("Tint Picture"), {1, {0, 0, 0, 0}, 60, true}},
    {235, trNoop("Erase Picture"), {1}},
    {236, trNoop("Set Weather Effect"), {"none", 5, 60, true}},
    {261, trNoop("Play Movie"), {""}},
    {281, trNoop("Change Map Display Name"), {0}},
    {282, trNoop("Change Tileset"), {1}},
    {283, trNoop("Change Battle Back"), {"", ""}},
    {284, trNoop("Change Parallax"), {"", false, false, 0, 0}},
    {302, trNoop("Shop Processing"), {0, 1, 0, 0, false}},
    {303, trNoop("Name Input Processing"), {1, 8}},
    {311, trNoop("Change HP"), {0, 1, 0, 0, 1, false}},
    {312, trNoop("Change MP"), {0, 1, 0, 0, 1}},
    {313, trNoop("Change State"), {0, 1, 0, 1}},
    {314, trNoop("Recover All"), {0, 1}},
    {315, trNoop("Change EXP"), {0, 1, 0, 0, 1, false}},
    {316, trNoop("Change Level"), {0, 1, 0, 0, 1, false}},
    {317, trNoop("Change Parameter"), {0, 1, 0, 0, 0, 1}},
    {318, trNoop("Change Skill"), {0, 1, 0, 1}},
    {319, trNoop("Change Equipment"), {1, 1, 0}},
    {320, trNoop("Change Name"), {1, ""}},
    {321, trNoop("Change Class"), {1, 1, false}},
    {322, trNoop("Change Actor Images"), {1, "", 0, "", 0, ""}},
    {323, trNoop("Change Vehicle Image"), {0, "", 0}},
    {324, trNoop("Change Nickname"), {1, ""}},
    {325, trNoop("Change Profile"), {1, ""}},
    {326, trNoop("Change TP"), {0, 1, 0, 0, 1}},
    {331, trNoop("Change Enemy HP"), {0, 0, 0, 1, false}},
    {332, trNoop("Change Enemy MP"), {0, 0, 0, 1}},
    {333, trNoop("Change Enemy State"), {0, 0, 1}},
    {334, trNoop("Enemy Recover All"), {0}},
    {335, trNoop("Enemy Appear"), {0}},
    {336, trNoop("Enemy Transform"), {0, 1}},
    {337, trNoop("Show Battle Animation"), {0, 1, false}},
    {340, trNoop("Abort Battle"), Json::array()},
    {342, trNoop("Change Enemy TP"), {0, 0, 0, 1}},
    {101, trNoop("Show Text"), {"", 0, 0, 2}},
    {401, trNoop("Text"), {""}},
    {102, trNoop("Show Choices"), {{"Yes", "No"}, 1, 0, 2, 0}},
    {103, trNoop("Input Number"), {1, 1}},
    {104, trNoop("Select Item"), {1, 2}},
    {105, trNoop("Show Scrolling Text"), {2, false}},
    {405, trNoop("Scrolling Text"), {""}},
    {108, trNoop("Comment"), {""}},
    {111, trNoop("Conditional Branch"), {0, 1, 0}},
    {112, trNoop("Loop"), Json::array()},
    {113, trNoop("Break Loop"), Json::array()},
    {115, trNoop("Exit Event Processing"), Json::array()},
    {117, trNoop("Common Event"), {1}},
    {118, trNoop("Label"), {""}},
    {119, trNoop("Jump to Label"), {""}},
    {121, trNoop("Control Switches"), {1, 1, 0}},
    {122, trNoop("Control Variables"), {1, 1, 0, 0, 0}},
    {123, trNoop("Control Self Switch"), {"A", 0}},
    {124, trNoop("Control Timer"), {0, 0}},
    {125, trNoop("Change Gold"), {0, 0, 0}},
    {126, trNoop("Change Items"), {1, 0, 0, 1}},
    {132, trNoop("Change Battle BGM"), Json::array({DEFAULT_AUDIO})},
    {133, trNoop("Change Victory ME"), Json::array({DEFAULT_AUDIO})},
    {139, trNoop("Change Defeat ME"), Json::array({DEFAULT_AUDIO})},
    {140, trNoop("Change Vehicle BGM"), Json::array({0, DEFAULT_AUDIO})},
    {201, trNoop("Transfer Player"), {0, 1, 0, 0, 0, 0}},
    {205, trNoop("Set Movement Route"), Json::array({-1, {{"list", Json::array({{{"code", 0}, {"parameters", Json::array()}}})}, {"repeat", false}, {"skippable", false}, {"wait", true}}})},
    {214, trNoop("Erase Event"), Json::array()},
    {221, trNoop("Fadeout Screen"), Json::array()},
    {222, trNoop("Fadein Screen"), Json::array()},
    {230, trNoop("Wait"), {60}},
    {241, trNoop("Play BGM"), Json::array({DEFAULT_AUDIO})},
    {242, trNoop("Fadeout BGM"), {10}},
    {243, trNoop("Save BGM"), Json::array()},
    {244, trNoop("Resume BGM"), Json::array()},
    {245, trNoop("Play BGS"), Json::array({DEFAULT_AUDIO})},
    {246, trNoop("Fadeout BGS"), {10}},
    {249, trNoop("Play ME"), Json::array({DEFAULT_AUDIO})},
    {250, trNoop("Play SE"), Json::array({DEFAULT_AUDIO})},
    {251, trNoop("Stop SE"), Json::array()},
    {301, trNoop("Battle Processing"), {0, 1, false, false}},
    {351, trNoop("Open Menu Screen"), Json::array()},
    {352, trNoop("Open Save Screen"), Json::array()},
    {353, trNoop("Game Over"), Json::array()},
    {354, trNoop("Return to Title Screen"), Json::array()},
    {355, trNoop("Script"), {""}},
    {.code = MV_PLUGIN, .name = trNoop("Plugin Command (MV)"), .defaults = {""}},
    {.code = MZ_PLUGIN, .name = trNoop("Plugin Command (MZ)"), .defaults = {"", "", "", Json::object()}},
};

const Command* definition(int code) {
  const auto it = std::ranges::find(COMMANDS, code, &Command::code);
  return it == std::end(COMMANDS) ? nullptr : it;
}

std::string caption(int code) {
  if (const auto* command = definition(code)) {
    return glacier::tr(command->name);
  }

  if (code == 408) {
    return glacier::tr("Comment");
  }

  if (code == 655) {
    return glacier::tr("Script");
  }

  return glacier::trFormat("Command {}", code);
}

bool plainText(int code) {
  return code == 401 || code == 405 || code == 108 || code == 408 || code == 355 || code == 655 || code == MV_PLUGIN || code == 118 || code == 119;
}

bool supported(int code, const Json& args) {
  if (!args.is_array()) {
    return false;
  }

  auto integer = [&](size_t i, int low, int high) {
    return i < args.size() && args[i].is_number_integer() && args[i] >= low && args[i] <= high;
  };

  if (plainText(code)) {
    return !args.empty() && args[0].is_string();
  }

  if (code == 105) {
    return integer(0, 1, 8) && args.size() > 1 && args[1].is_boolean();
  }

  if (code == 101) {
    return args.size() >= 4 && args[0].is_string() && integer(1, 0, 7) && integer(2, 0, 2) && integer(3, 0, 2) && (args.size() == 4 || args[4].is_string());
  }

  if (code == 122) {
    if (!integer(0, 1, 9999) || !integer(1, 1, 9999) || !integer(2, 0, 5) || !integer(3, 0, 4)) {
      return false;
    }

    switch (args[3].get<int>()) {
    case 0:
      return integer(4, -99999999, 99999999);
    case 1:
      return integer(4, 1, 9999);
    case 2:
      return integer(4, -99999999, 99999999) && integer(5, -99999999, 99999999);
    case 3:
      return integer(4, 0, 8) && integer(5, -1, 9999) && integer(6, 0, 9999);
    case 4:
      return args.size() > 4 && args[4].is_string();
    }

    return false;
  }

  if (code == 121) {
    return integer(0, 1, 9999) && integer(1, 1, 9999) && integer(2, 0, 1) && args[0] <= args[1];
  }

  if (code == 123) {
    return integer(1, 0, 1) && (args[0] == "A" || args[0] == "B" || args[0] == "C" || args[0] == "D");
  }

  if (code == 124) {
    return integer(0, 0, 1) && ((args[0] == 1 && args.size() == 1) || integer(1, 0, 5999));
  }

  if (code == 230) {
    return integer(0, 1, 9999);
  }

  return false;
}

using Item = std::pair<int, const char*>;
using Options = std::vector<Item>;
const Json CONDITION_DEFAULTS[] = {{0, 1, 0}, {1, 1, 0, 0, 0}, {2, "A", 0},   {3, 60, 0},     {4, 1, 0},  {5, 0, 0}, {6, -1, 2},
                                   {7, 0, 0}, {8, 1},          {9, 1, false}, {10, 1, false}, {11, "ok"}, {12, ""},  {13, 0}};
const Options ON_OFF{{0, trNoop("ON")}, {1, trNoop("OFF")}};
const Options CHANGE{{0, trNoop("Increase")}, {1, trNoop("Decrease")}};
const Options SOURCE{{0, trNoop("Constant")}, {1, trNoop("Variable")}};
const Options DIRECTIONS{{0, trNoop("Retain")}, {2, trNoop("Down")}, {4, trNoop("Left")}, {6, trNoop("Right")}, {8, trNoop("Up")}};

std::string lines(const Json& choices) {
  std::string result;
  for (size_t i = 0; i < choices.size(); ++i) {
    if (i) {
      result += '\n';
    }

    result += choices[i].get_ref<const std::string&>();
  }

  return result;
}
} // namespace

void EventCommandDialog::buildFields() {
  m_fields.clear();
  if (!m_command.contains("parameters") || !m_command["parameters"].is_array()) {
    return;
  }

  auto& args = m_command["parameters"];
  auto field = [&](size_t index, const char* label, int low = 0, int high = 9999, Options options = {}) {
    if (index >= args.size()) {
      return;
    }

    const auto& value = args[index];
    if (!value.is_number_integer() && !value.is_string() && !value.is_boolean()) {
      return;
    }

    m_fields.push_back({index, label, low, high, std::move(options), {}});
  };

  auto select = [&](size_t index, const char* label, Options options) {
    field(index, label, 0, 0, std::move(options));
  };

  auto is = [&](size_t i, int value) {
    return i < args.size() && args[i] == value;
  };

  auto quantity = [&](size_t i) {
    select(i, trNoop("Operation"), CHANGE);
    select(i + 1, trNoop("Amount source"), SOURCE);
    field(i + 2, is(i + 1, 1) ? trNoop("Variable ID") : trNoop("Amount"), is(i + 1, 1) ? 1 : 0, is(i + 1, 1) ? 9999 : 99999999);
  };

  switch (m_code) {
  case 127:
  case 128:
    field(0, m_code == 127 ? trNoop("Weapon ID") : trNoop("Armor ID"), 1);
    quantity(1);
    field(4, trNoop("Include equipment"));
    break;
  case 129:
    field(0, trNoop("Actor ID"), 1);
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
    if (offset) {
      field(0, trNoop("Picture ID"), 1, 100);
    }

    if (args.size() > offset && args[offset].is_array()) {
      const auto& color = args[offset];
      constexpr std::array labels{trNoop("Red"), trNoop("Green"), trNoop("Blue"), trNoop("Gray")};
      for (size_t i = 0; i < color.size() && i < 4; ++i) {
        if (color[i].is_number_integer()) {
          m_fields.push_back({offset, i == 3 && m_code == 224 ? trNoop("Intensity") : labels[i], i == 3 || m_code == 224 ? 0 : -255, 255, {}, {}, i});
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
    select(1, trNoop("Destination"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}});
    field(2, is(1, 1) ? trNoop("Map variable ID") : trNoop("Map ID"), 1);
    field(3, is(1, 1) ? trNoop("X variable ID") : trNoop("X"), is(1, 1) ? 1 : 0);
    field(4, is(1, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(1, 1) ? 1 : 0);
    break;
  case 203:
    field(0, trNoop("Event ID (0 this event)"));
    select(1, trNoop("Destination"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}, {2, trNoop("Exchange")}});
    field(2, is(1, 2) ? trNoop("Exchange with event") : is(1, 1) ? trNoop("X variable ID") : trNoop("X"), is(1, 1) ? 1 : 0);
    if (!is(1, 2)) {
      field(3, is(1, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(1, 1) ? 1 : 0);
    }

    select(4, trNoop("Direction"), DIRECTIONS);
    break;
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
    field(0, trNoop("Character ID"), -1);
    field(1, m_code == 212 ? trNoop("Animation ID") : trNoop("Balloon ID"), 1);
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
    select(3, trNoop("Position"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}});
    field(4, is(3, 1) ? trNoop("X variable ID") : trNoop("X"), is(3, 1) ? 1 : -9999);
    field(5, is(3, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(3, 1) ? 1 : -9999);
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
    field(0, trNoop("Tileset ID"), 1);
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
    field(1, trNoop("Product ID"), 1);
    select(2, trNoop("Price"), {{0, trNoop("Standard")}, {1, trNoop("Custom")}});
    if (is(2, 1)) {
      field(3, trNoop("Amount"), 0, 99999999);
    }

    field(4, trNoop("Purchase only"));
    break;
  case 303:
    field(0, trNoop("Actor ID"), 1);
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
    select(0, trNoop("Actor"), {{0, trNoop("Direct")}, {1, trNoop("Variable")}});
    field(1, is(0, 1) ? trNoop("Variable ID") : trNoop("Actor ID (0 entire party)"), is(0, 1) ? 1 : 0);
    if (m_code == 313 || m_code == 318) {
      select(2, trNoop("Operation"), {{0, trNoop("Add")}, {1, trNoop("Remove")}});
      field(3, m_code == 313 ? trNoop("State ID") : trNoop("Skill ID"), 1);
    } else if (m_code == 317) {
      select(2, trNoop("Parameter"),
             {{0, trNoop("Max HP")},
              {1, trNoop("Max MP")},
              {2, trNoop("Attack")},
              {3, trNoop("Defense")},
              {4, trNoop("Magic attack")},
              {5, trNoop("Magic defense")},
              {6, trNoop("Agility")},
              {7, trNoop("Luck")}});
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
    field(0, trNoop("Actor ID"), 1);
    field(1, trNoop("Equipment type"), 1);
    field(2, trNoop("Equipment ID (0 none)"));
    break;
  case 320:
  case 324:
  case 325:
    field(0, trNoop("Actor ID"), 1);
    field(1, m_code == 320 ? trNoop("Name") : m_code == 324 ? trNoop("Nickname") : trNoop("Profile"));
    break;
  case 321:
    field(0, trNoop("Actor ID"), 1);
    field(1, trNoop("Class ID"), 1);
    field(2, trNoop("Keep level"));
    break;
  case 322:
    field(0, trNoop("Actor ID"), 1);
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
      field(2, trNoop("State ID"), 1);
    }

    if (m_code == 336) {
      field(1, trNoop("Enemy ID"), 1);
    }

    if (m_code == 337) {
      field(1, trNoop("Animation ID"), 1);
      field(2, trNoop("All enemies"));
    }

    break;
  case 102:
    if (!args.empty() && args[0].is_array() && std::ranges::all_of(args[0], [](const Json& item) {
          return item.is_string();
        })) {
      m_fields.push_back({0, trNoop("Choices (one per line)"), 0, 0, {}, {}});
    }

    field(1, trNoop("Cancel choice"), -2, 5);
    field(2, trNoop("Default choice"), -1, 5);
    select(3, trNoop("Position"), {{0, trNoop("Left")}, {1, trNoop("Middle")}, {2, trNoop("Right")}});
    select(4, trNoop("Background"), {{0, trNoop("Window")}, {1, trNoop("Dim")}, {2, trNoop("Transparent")}});
    break;
  case 103:
    field(0, trNoop("Variable ID"), 1);
    field(1, trNoop("Digits"), 1, 8);
    break;
  case 104:
    field(0, trNoop("Variable ID"), 1);
    select(1, trNoop("Item type"), {{1, trNoop("Regular Item")}, {2, trNoop("Key Item")}, {3, trNoop("Hidden Item A")}, {4, trNoop("Hidden Item B")}});
    break;
  case 105:
    field(0, trNoop("Speed"), 1, 8);
    field(1, trNoop("Disable fast-forward"));
    break;
  case 111: {
    static constexpr std::array labels{trNoop("Switch"), trNoop("Variable"), trNoop("Self Switch"), trNoop("Timer"), trNoop("Actor"),  trNoop("Enemy"),  trNoop("Character"),
                                       trNoop("Gold"),   trNoop("Item"),     trNoop("Weapon"),      trNoop("Armor"), trNoop("Button"), trNoop("Script"), trNoop("Vehicle")};
    if (args.empty() || !args[0].is_number_integer() || args[0] < 0 || args[0] >= labels.size()) {
      break;
    }

    Options conditions;
    for (size_t i = 0; i < labels.size(); ++i) {
      conditions.emplace_back(int(i), labels[i]);
    }

    select(0, trNoop("Condition"), std::move(conditions));
    const int type = args[0].get<int>();
    if (type == 0) {
      field(1, trNoop("Switch ID"), 1);
      select(2, trNoop("State"), ON_OFF);
    } else if (type == 1) {
      field(1, trNoop("Variable ID"), 1);
      select(2, trNoop("Compare with"), SOURCE);
      field(3, is(2, 1) ? trNoop("Variable ID") : trNoop("Value"), is(2, 1) ? 1 : -99999999, is(2, 1) ? 9999 : 99999999);
      select(4, trNoop("Comparison"), {{0, "="}, {1, "≥"}, {2, "≤"}, {3, ">"}, {4, "<"}, {5, "≠"}});
    } else if (type == 2) {
      field(1, trNoop("Self switch (A–D)"));
      select(2, trNoop("State"), ON_OFF);
    } else if (type == 3) {
      field(1, trNoop("Seconds"), 0, 5999);
      select(2, trNoop("Comparison"), {{0, trNoop("At least")}, {1, trNoop("At most")}});
    } else if (type == 4 || type == 5) {
      field(1, type == 4 ? trNoop("Actor ID") : trNoop("Enemy index"), type == 4 ? 1 : 0, type == 4 ? 9999 : 7);
      if (type == 4) {
        select(2, trNoop("Test"), {{0, trNoop("In party")}, {1, trNoop("Name")}, {2, trNoop("Class")}, {3, trNoop("Skill")}, {4, trNoop("Weapon")}, {5, trNoop("Armor")}, {6, trNoop("State")}});
      } else {
        select(2, trNoop("Test"), {{0, trNoop("Appeared")}, {1, trNoop("State")}});
      }

      if (!is(2, 0)) {
        field(3, type == 4 && is(2, 1) ? trNoop("Name") : trNoop("Condition ID"), 1);
      }
    } else if (type == 13) {
      select(1, trNoop("Vehicle"), {{0, trNoop("Boat")}, {1, trNoop("Ship")}, {2, trNoop("Airship")}});
    } else if (type == 6) {
      field(1, trNoop("Character ID"), -1);
      select(2, trNoop("Facing"), DIRECTIONS);
    } else if (type == 7) {
      field(1, trNoop("Gold"), 0, 99999999);
      select(2, trNoop("Comparison"), {{0, trNoop("At least")}, {1, trNoop("At most")}, {2, trNoop("Less than")}});
    } else {
      field(1, labels[type], type == 8 || type == 9 || type == 10 ? 1 : 0);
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
    field(0, trNoop("Common event ID"), 1);
    break;
  case 122:
    field(0, trNoop("First variable"), 1);
    field(1, trNoop("Last variable"), 1);
    select(2, trNoop("Operation"), {{0, trNoop("Set")}, {1, trNoop("Add")}, {2, trNoop("Subtract")}, {3, trNoop("Multiply")}, {4, trNoop("Divide")}, {5, trNoop("Modulo")}});
    if (is(3, 0) || is(3, 1)) {
      select(3, trNoop("Operand"), SOURCE);
    }

    if (is(3, 2)) {
      field(4, trNoop("Minimum"), -99999999, 99999999);
      field(5, trNoop("Maximum"), -99999999, 99999999);
    } else if (is(3, 3)) {
      field(5, trNoop("Data ID"));
      field(6, trNoop("Property"));
    } else {
      field(4, is(3, 1) ? trNoop("Variable ID") : is(3, 4) ? trNoop("Script") : trNoop("Value"), is(3, 1) ? 1 : -99999999, is(3, 1) ? 9999 : 99999999);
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
    field(0, trNoop("Item ID"), 1);
    quantity(1);
    break;
  case 140:
    select(0, trNoop("Vehicle"), {{0, trNoop("Boat")}, {1, trNoop("Ship")}, {2, trNoop("Airship")}});
    break;
  case 201:
    select(0, trNoop("Destination"), {{0, trNoop("Direct")}, {1, trNoop("Variables")}});
    field(1, is(0, 1) ? trNoop("Map variable ID") : trNoop("Map ID"), 1);
    field(2, is(0, 1) ? trNoop("X variable ID") : trNoop("X"), is(0, 1) ? 1 : 0);
    field(3, is(0, 1) ? trNoop("Y variable ID") : trNoop("Y"), is(0, 1) ? 1 : 0);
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
    select(0, trNoop("Encounter"), {{0, trNoop("Direct")}, {1, trNoop("Variable")}, {2, trNoop("Random encounter")}});
    if (!is(0, 2)) {
      field(1, is(0, 1) ? trNoop("Variable ID") : trNoop("Troop ID"), 1);
    }

    field(2, trNoop("Allow escape"));
    field(3, trNoop("Allow defeat"));
    break;
  case 357:
    field(0, trNoop("Plugin"));
    field(1, trNoop("Command"));
    field(2, trNoop("Display name"));
    if (args.size() > 3 && args[3].is_object()) {
      for (const auto& [key, value] : args[3].items()) {
        if (value.is_string()) {
          m_fields.push_back({3, key, 0, 0, {}, key});
        }
      }
    }

    break;
  }
}

Json& EventCommandDialog::fieldValue(const Field& field) {
  auto& value = m_command["parameters"][field.index];
  if (field.component) {
    return value[*field.component];
  }

  return field.key ? value[*field.key] : value;
}

void EventCommandDialog::updateFields() {
  for (size_t i = 0; i < m_fields.size(); ++i) {
    const auto& field = m_fields[i];
    const auto& value = fieldValue(field);
    std::string text;
    if (value.is_string()) {
      text = value.get<std::string>();
    } else if (value.is_array()) {
      text = lines(value);
    } else if (value.is_boolean()) {
      text = value == true ? glacier::tr("Yes") : glacier::tr("No");
    } else if (value.is_number_integer()) {
      text = std::to_string(value.get<int64_t>());
      for (const auto& [id, name] : field.options) {
        if (value == id) {
          text = glacier::tr(name);
        }
      }
    }

    std::ranges::replace(text, '\n', ' ');
    auto label = field.key ? field.label : glacier::tr(field.label);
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
    auto label = field.key ? field.label : glacier::tr(field.label);
    if (value.is_number_integer() && field.options.empty()) {
      label += std::format("  ({} – {})", field.low, field.high);
    }

    m_bodyLabel->setText(label);
    if (!field.options.empty() || value.is_boolean()) {
      m_options->clear();
      m_options->setVisible(true);
      if (value.is_boolean()) {
        m_options->addItem(glacier::tr("No"));
        m_options->addItem(glacier::tr("Yes"));
        m_options->setCurrentRow(value == true ? 1 : 0);
      } else {
        for (const auto& [id, label] : field.options) {
          m_options->addItem(glacier::tr(label));
          if (value == id) {
            m_options->setCurrentRow(m_options->count() - 1);
          }
        }
      }
    } else {
      m_body->setVisible(true);
      if (value.is_array()) {
        m_body->setText(lines(value));
      } else if (value.is_string()) {
        m_body->setText(value.get<std::string>());
      } else {
        m_body->setText(std::to_string(value.get<int64_t>()));
      }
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

  if (m_fields.empty()) {
    return;
  }

  const auto& args = m_command["parameters"];
  for (const auto& field : m_fields) {
    const auto& value = fieldValue(field);
    if (!value.is_number_integer()) {
      continue;
    }

    if (field.options.empty()) {
      if (value < field.low || value > field.high) {
        fail(trNoop("Value outside the allowed range."));
      }
    } else if (std::ranges::none_of(field.options, [&](const auto& option) {
                 return value == option.first;
               })) {
      fail(trNoop("Select a valid option."));
    }
  }

  if (m_code == 102 && args[0].is_array()) {
    if (args[0].empty() || args[0].size() > 6) {
      fail(trNoop("Enter one to six choices."));
    } else {
      for (size_t i = 1; i <= 2 && i < args.size(); ++i) {
        if (args[i].is_number_integer() && args[i] >= int(args[0].size())) {
          fail(trNoop("Choice index exceeds the number of choices."));
        }
      }
    }
  }

  if (m_code == 122 && args.size() > 1 && args[0] > args[1]) {
    fail(trNoop("First variable must not exceed the last."));
  }

  if (m_code == 122 && args.size() > 5 && args[3] == 2 && args[4] > args[5]) {
    fail(trNoop("Minimum must not exceed maximum."));
  }

  if (m_code == 123 || (m_code == 111 && args.size() > 1 && args[0] == 2)) {
    const auto& letter = args[m_code == 123 ? 0 : 1];
    if (letter != "A" && letter != "B" && letter != "C" && letter != "D") {
      fail(trNoop("Choose self switch A, B, C or D."));
    }
  }

  if (m_code == 236 && args[0] != "none" && args[0] != "rain" && args[0] != "storm" && args[0] != "snow") {
    fail(trNoop("Choose none, rain, storm or snow."));
  }

  if (m_code == MZ_PLUGIN &&
      (args.size() < 2 || !args.at(0).is_string() || !args.at(1).is_string() || args.at(0).get_ref<const std::string&>().empty() || args.at(1).get_ref<const std::string&>().empty())) {
    fail(trNoop("Enter a plugin and a command name."));
  }
}

bool EventCommandDialog::loadForm() {
  m_form = emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerType<EllipsisButton>("EllipsisButton", "Buttons", "PushButton");
  m_form->factory().registerType<MessageInputForm>("MessageInputForm", "Events", "Widget");
  m_form->factory().registerType<ConditionalForm>("ConditionalForm", "Events", "Widget");
  m_form->factory().registerType<VariableOperandForm>("VariableOperandForm", "Events", "Widget");
  m_form->factory().registerType<ShowTextForm>("ShowTextForm", "Events", "Widget");
  FormBindings form(*m_form, "EventCommandDialog");
  if (!form.load<glacier::generated::EVENT_COMMAND_DIALOG>()) {
    return false;
  }

  form.bind(m_pluginRow, "pluginSelector");
  form.bind(m_pluginGroup, "registeredPluginGroup");
  form.bind(m_plugins, "registeredPlugin");
  form.bind(m_registered, "registeredCommand");
  form.bind(m_openPlugin, "openRegistered");
  form.bind(m_assetRow, "assetRow");
  form.bind(m_heading, "assetLabel");
  form.bind(m_chooseImage, "chooseImage");
  form.bind(m_chooseAudio, "chooseAudio");
  form.bind(m_fieldRows, "fieldRows");
  form.bind(m_table, "fields");
  form.bind(m_options, "options");
  form.bind(m_bodyLabel, "bodyLabel");
  form.bind(m_input, "messageInput");
  form.bind(m_branch, "conditional");
  form.bind(m_variables, "variableForm");
  form.bind(m_message, "showText");
  form.bind(m_batch, "batch");
  form.bind(m_scrollGroup, "scrollGroup");
  form.bind(m_speedGroup, "speedGroup");
  form.bind(m_scrollText, "scrollText");
  form.bind(m_stage, "scrollStage");
  form.bind(m_speed, "scrollSpeed");
  form.bind(m_preview, "scrollPreview");
  form.bind(m_noFast, "noFast");
  form.bind(m_bodyRow, "bodyRow");
  form.bind(m_body, "parameters");
  form.bind(m_waitRow, "numberRow0");
  form.bind(m_framesLabel, "numberLabel0");
  form.bind(m_frames, "number0");
  form.bind(m_switchTargets, "switchTargets");
  form.bind(m_operation, "operation");
  form.bind(m_selfTarget, "selfTarget");
  form.bind(m_letter, "selfLetter");
  form.bind(m_timerOperation, "timerOperation");
  form.bind(m_timerTime, "timerTime");
  form.bind(m_start, "timerStart");
  form.bind(m_stop, "timerStop");
  form.bind(m_minutes, "timerMinutes");
  form.bind(m_seconds, "timerSeconds");
  form.bind(m_single, "single");
  form.bind(m_range, "range");
  form.bind(m_on, "switchOn");
  form.bind(m_off, "switchOff");
  form.bind(m_first, "firstSwitch");
  form.bind(m_last, "lastSwitch");
  form.bind(m_singleId, "singleId");
  form.bind(m_pickSwitch, "pickSwitch");
  form.bind(m_elseBranch, "createElseBranch");
  form.bind(m_status, "status");
  form.bind(m_buttonRow, "footer");
  form.bind(m_run, "runScript");
  form.bind(m_change, "changeCommand");
  form.bind(m_buttons[0], "ok");
  form.bind(m_buttons[1], "cancel");
  if (!form.valid() || !m_message->ready() || !m_variables->ready() || !m_branch->ready() || !m_input->ready()) {
    return false;
  }

  auto* rows = m_fieldRows->setLayout<glacier::VBoxLayout>();
  rows->setMargins({});
  rows->setSpacing(m_form->rootWidget()->layout()->spacing());
  for (auto* widget : std::array<glacier::Widget*, 4>{m_table, m_options, m_body, m_bodyRow}) {
    widget->setSizePolicy(glacier::SizePolicy::ignored());
  }

  return true;
}

EventCommandDialog::EventCommandDialog()
: glacier::Dialog(glacier::tr("Event Command"))
, m_window([](int code) {
  const auto* item = definition(code);
  return caption(code) + (item && !item->defaults.empty() ? "…" : "");
}) {
  setOpen(false);
  m_ready = loadForm();
  if (!m_ready) {
    return;
  }

  m_pluginRow->setVisible(false);
  m_plugins->currentIndexChanged.connect([this](int) {
    refreshCommands();
  });
  m_openPlugin->clicked.connect([this] {
    choosePluginCommand();
  });

  m_change->clicked.connect([this] {
    m_window.open(m_mz, m_code);
  });

  m_window.presetSelected.connect([this](const Json& commands) {
    if (m_initial) {
      m_command = commands;
      accept();
    }
  });

  m_window.accepted.connect([this] {
    choose(m_window.selection());
  });

  m_window.rejected.connect([this] {
    if (m_initial) {
      reject();
    }
  });

  m_chooseImage->clicked.connect([this] {
    if (!m_chooseImage->isVisible()) {
      return;
    }

    const auto& args = m_command.at("parameters");
    if (m_code == 283) {
      m_images.openPair("battlebacks1", "battlebacks2", args[0].get<std::string>(), args[1].get<std::string>());
    } else if (m_code == 284) {
      m_images.open("parallaxes", args[0].get<std::string>());
    } else if (m_code == 231) {
      m_images.open("pictures", args[1].get<std::string>());
    }
  });

  m_message->faceRequested.connect([this] {
    const auto& args = m_message->parameters();
    m_images.openFace(args[0].get<std::string>(), args[1].get<int>());
  });

  m_message->changed.connect([this] {
    if (!m_loading && isMessage()) {
      m_command["parameters"] = m_message->parameters();
      validate();
    }
  });

  m_batch->toggled.connect([this](bool) {
    if (!m_loading && isMessage()) {
      validate();
    }
  });

  m_images.accepted.connect([this] {
    if (isMessage()) {
      m_message->setFace(m_images.selectedImage(), m_images.faceIndex());
      return;
    }

    auto& args = m_command["parameters"];
    args[m_code == 231 ? 1 : 0] = m_images.selectedImage();
    if (m_code == 283) {
      args[1] = m_images.selectedImage2();
    }

    populate();
  });

  m_chooseAudio->clicked.connect([this] {
    if (auto type = category(m_code); type && m_chooseAudio->isEnabled()) {
      m_picker.open(*type, m_command["parameters"][audioIndex(m_code)]);
    }
  });

  m_picker.accepted.connect([this] {
    m_command["parameters"][audioIndex(m_code)] = m_picker.audio();
    populate();
  });

  finished.connect([this](glacier::DialogCode) {
    if (m_scriptPreview && m_scriptPreview->isOpen()) {
      m_scriptPreview->reject();
    }

    m_message->hidePopups();
    m_input->hidePopups();
    m_branch->hidePopups();
    m_plugins->hidePopup();
    m_registered->hidePopup();
    if (m_plugin && m_plugin->isOpen()) {
      m_plugin->setOpen(false);
    }

    m_letter->hidePopup();
    m_variables->category()->hidePopup();
    if (m_switchPicker.isOpen()) {
      m_switchPicker.reject();
    }

    m_pending = nullptr;
    for (auto& row : m_rows) {
      row.combo->hidePopup();
    }

    m_window.setOpen(false);
    if (m_images.isOpen()) {
      m_images.reject();
    }

    if (m_picker.isOpen()) {
      m_picker.reject();
    }

    if (m_route.isOpen()) {
      m_route.reject();
    }
  });

  m_route.accepted.connect([this] {
    m_command["parameters"][0] = m_route.target();
    m_command["parameters"][1] = m_route.route();
    accept();
  });

  m_route.rejected.connect([this] {
    if (isOpen()) {
      reject();
    }
  });

  m_table->setHeaders({"", ""});
  m_table->setHeaderVisible(false);
  m_table->rowSelected.connect([this](int row) {
    if (!m_loading && !m_direct) {
      selectField(row);
    }
  });

  m_options->rowSelected.connect([this](int option) {
    changeOption(m_table->selectedRow(), option);
  });

  m_run->clicked.connect([this] {
    previewScript();
  });

  m_body->textChanged.connect([this](std::string_view text) {
    if (!m_loading) {
      edit(text);
    }
  });

  for (auto* spin : {m_frames, m_singleId, m_first, m_last}) {
    spin->setRange(1, 9999);
  }

  m_frames->valueChanged.connect([this](int value) {
    if (!m_loading && m_mode == Mode::Wait) {
      m_command["parameters"][0] = value;
    }
  });

  m_scrollText->setSizePolicy(glacier::SizePolicy::ignored());
  m_speed->setRange(1, 8);
  m_speed->valueChanged.connect([this](int value) {
    if (!m_loading && isScrolling()) {
      m_command["parameters"][0] = value;
    }
  });

  m_noFast->toggled.connect([this](bool enabled) {
    if (!m_loading && isScrolling()) {
      m_command["parameters"][1] = enabled;
    }
  });

  m_preview->clicked.connect([this] {
    previewScroll(!m_stage->isVisible());
  });

  m_input->changed.connect([this] {
    if (!m_loading && m_mode == Mode::MessageInput) {
      m_command["parameters"] = m_input->parameters();
      validate();
    }
  });

  m_branch->changed.connect([this] {
    if (!m_loading && m_mode == Mode::Conditional) {
      m_command["parameters"] = m_branch->parameters();
    }
  });

  m_variables->changed.connect([this] {
    if (!m_loading && m_mode == Mode::Variables) {
      m_variables->write(m_command["parameters"]);
      updateSwitches();
    }
  });

  m_variables->chooseVariable.connect([this] {
    m_operandPicker = true;
    if (m_switchSource) {
      m_switchSource->openControlPicker(m_switchPicker, m_variables->variableId(), true);
    }
  });

  m_pickSwitch->clicked.connect([this] {
    m_operandPicker = false;
    if (m_switchSource) {
      m_switchSource->openControlPicker(m_switchPicker, m_singleId->value(), m_mode == Mode::Variables);
    }
  });

  m_switchPicker.accepted.connect([this] {
    if (m_operandPicker) {
      m_variables->setVariableId(m_switchPicker.selectedId());
    } else {
      m_singleId->setValue(m_switchPicker.selectedId());
    }
  });

  m_switchPicker.finished.connect([this](glacier::DialogCode) {
    updateSwitches();
  });

  m_single->toggled.connect([this](bool) {
    updateSwitches();
  });

  m_singleId->valueChanged.connect([this](int) {
    updateSwitches();
  });

  m_first->valueChanged.connect([this](int id) {
    if (!m_loading && m_last->value() < id) {
      m_last->setValue(id);
    }

    updateSwitches();
  });

  m_last->valueChanged.connect([this](int) {
    updateSwitches();
  });

  m_elseBranch->setVisible(false);
  m_on->toggled.connect([this](bool on) {
    if (!m_loading && (m_mode == Mode::Switches || m_mode == Mode::SelfSwitch)) {
      m_command["parameters"][m_mode == Mode::SelfSwitch ? 1 : 2] = on ? 0 : 1;
    }
  });

  m_letter->setItems({"A", "B", "C", "D"});
  m_letter->currentIndexChanged.connect([this](int index) {
    if (!m_loading && m_mode == Mode::SelfSwitch && index >= 0 && index < 4) {
      m_command["parameters"][0] = std::string(1, char('A' + index));
    }
  });

  m_minutes->setRange(0, 99);
  m_seconds->setRange(0, 59);
  const auto updateTimer = [this](int) {
    if (m_loading || m_mode != Mode::Timer) {
      return;
    }

    auto& args = m_command["parameters"];
    args[0] = m_start->isChecked() ? 0 : 1;
    m_minutes->setEnabled(m_start->isChecked());
    m_seconds->setEnabled(m_start->isChecked());
    // librpgm serializes a stop operation without a duration. Leave extended commands intact.
    if (m_start->isChecked()) {
      args[1] = m_minutes->value() * 60 + m_seconds->value();
    } else if (args.size() == 2) {
      args.erase(1);
    }
  };

  m_minutes->valueChanged.connect(updateTimer);
  m_seconds->valueChanged.connect(updateTimer);
  m_start->toggled.connect(updateTimer);
  m_buttons[0]->clicked.connect([this] {
    if (m_valid) {
      accept();
    }
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  m_translationChange = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

void EventCommandDialog::updateSwitches() {
  const bool variables = m_mode == Mode::Variables;
  if (m_loading || (!variables && m_mode != Mode::Switches)) {
    return;
  }

  const bool single = m_single->isChecked();
  m_first->setEnabled(!single);
  m_last->setEnabled(!single);
  m_pickSwitch->setVisible(m_switchSource != nullptr);
  m_pickSwitch->setEnabled(single);
  m_singleId->setVisible(!m_switchSource);
  m_singleId->setEnabled(single);
  if (m_switchSource) {
    m_pickSwitch->setText(m_switchSource->controlLabel(m_singleId->value(), variables));
  }

  auto& args = m_command["parameters"];
  args[0] = single ? m_singleId->value() : m_first->value();
  args[1] = single ? m_singleId->value() : m_last->value();
  m_valid = args[0] <= args[1];
  if (variables) {
    if (m_switchSource) {
      m_variables->setVariableLabel(m_switchSource->controlLabel(m_variables->variableId(), true));
    }

    if (!m_valid) {
      m_error = trNoop("Last variable must be at least the first.");
    } else if (args[3] == 2 && args[4] > args[5]) {
      m_valid = false;
      m_error = trNoop("Maximum must be at least the minimum.");
    }
  }

  validate();
}

bool EventCommandDialog::addFieldRow() {
  FieldRow row;
  row.form = m_fieldRows->emplaceChild<glacier::JsonLayout>();
  row.form->setVisible(false);
  FormBindings form(*row.form, "EventCommandField");
  if (!form.load<glacier::generated::EVENT_COMMAND_FIELD>()) {
    return false;
  }

  form.bind(row.label, "label");
  form.bind(row.spin, "integer");
  form.bind(row.combo, "choice");
  form.bind(row.check, "flag");
  form.bind(row.text, "string");
  if (!form.valid()) {
    return false;
  }

  row.text->setLineNumbersVisible(false);
  row.text->setSizePolicy(glacier::SizePolicy::ignored());
  m_fieldRows->layout()->addWidget(row.form);
  const auto i = m_rows.size();
  row.spin->valueChanged.connect([this, i](int value) {
    if (m_loading || !m_direct || i >= m_fields.size()) {
      return;
    }

    fieldValue(m_fields[i]) = value;
    updateFields();
    validateFields();
    validate();
  });

  row.check->toggled.connect([this, i](bool checked) {
    if (!m_loading && m_direct && i < m_fields.size()) {
      changeOption(int(i), checked ? 1 : 0);
    }
  });

  row.combo->currentIndexChanged.connect([this, i](int option) {
    if (!m_loading && m_direct && i < m_fields.size()) {
      changeOption(int(i), option);
    }
  });

  row.text->textChanged.connect([this, i](std::string_view text) {
    if (m_loading || !m_direct || i >= m_fields.size()) {
      return;
    }

    fieldValue(m_fields[i]) = std::string(text);
    updateFields();
    validateFields();
    validate();
  });

  m_rows.push_back(row);
  return true;
}

void EventCommandDialog::useForm(bool enabled) {
  if (enabled == m_direct) {
    return;
  }

  // Cache one form per active field. A missing template still leaves the
  // scrollable parameter list and its value editor available.
  if (enabled) {
    if (!m_fieldTemplateAvailable) {
      return;
    }

    while (m_rows.size() < m_fields.size()) {
      if (!addFieldRow()) {
        m_fieldTemplateAvailable = false;
        return;
      }
    }
  }

  m_direct = enabled;
  m_pending = nullptr;
  if (!enabled) {
    m_fieldRows->setVisible(false);
    for (auto& row : m_rows) {
      row.form->setVisible(false);
      row.combo->hidePopup();
      row.label->setVisible(false);
      for (auto* widget : row.controls()) {
        widget->setFocused(false);
        widget->setObjectName({});
        widget->setVisible(false);
      }
    }

    if (m_mode == Mode::Fields) {
      m_table->setVisible(m_fields.size() > 1);
      selectField(m_table->selectedRow());
    }

    return;
  }

  const bool focused = m_table->isFocused() || m_options->isFocused() || m_body->isFocused();
  for (glacier::Widget* item : std::array<glacier::Widget*, 4>{m_table, m_body, m_bodyLabel, m_options}) {
    item->setFocused(false);
    item->setVisible(false);
  }

  m_fieldRows->setVisible(true);
  m_loading = true;
  for (size_t i = 0; i < m_fields.size(); ++i) {
    auto& row = m_rows[i];
    row.form->setVisible(true);
    const auto& field = m_fields[i];
    const auto& value = fieldValue(field);
    const auto label = field.key ? field.label : glacier::tr(field.label);
    row.label->setText(label);
    row.label->setVisible(!value.is_boolean());
    if (value.is_boolean()) {
      row.check->setText(label);
      row.check->setChecked(value == true);
      row.active = row.check;
    } else if (!field.options.empty()) {
      std::vector<std::string> names;
      int current = 0;
      for (const auto& [id, name] : field.options) {
        if (value == id) {
          current = int(names.size());
        }

        names.push_back(glacier::tr(name));
      }

      row.combo->setItems(std::move(names));
      row.combo->setCurrentIndex(current);
      row.active = row.combo;
    } else if (value.is_string()) {
      row.text->setText(value.get<std::string>());
      row.active = row.text;
    } else {
      row.spin->setRange(field.low, field.high);
      row.spin->setValue(value.get<int>());
      row.active = row.spin;
    }

    row.label->setBuddy(row.active);
    row.active->setObjectName("field" + std::to_string(i));
    for (auto* widget : row.controls()) {
      widget->setVisible(widget == row.active);
      widget->setFocused(widget == row.active && focused && int(i) == m_table->selectedRow());
    }
  }

  m_loading = false;
}

void EventCommandDialog::changeOption(int row, int option) {
  if (m_loading || row < 0 || option < 0 || size_t(row) >= m_fields.size()) {
    return;
  }

  const bool direct = m_direct;
  if (direct) {
    useForm(false);
  }

  auto& field = m_fields[row];
  auto& value = fieldValue(field);
  if (m_code == 111 && field.index == 0 && size_t(option) < field.options.size()) {
    auto& args = m_command["parameters"];
    m_conditions[value.get<int>()] = args;
    const int next = field.options[option].first;
    const auto it = m_conditions.find(next);
    args = it != m_conditions.end() ? it->second : CONDITION_DEFAULTS[next];
  } else if (value.is_boolean()) {
    value = option == 1;
  } else if (size_t(option) < field.options.size()) {
    value = field.options[option].first;
  }

  if (m_code == 111 && field.index == 2) {
    auto& args = m_command["parameters"];
    if ((args[0] == 4 || args[0] == 5) && args[2] != 0) {
      const bool name = args[0] == 4 && args[2] == 1;
      if (args.size() < 4 || args[3].is_string() != name) {
        args[3] = name ? Json("") : Json(1);
      }
    }
  }

  if (m_code == 124 && value == 0 && m_command["parameters"].size() == 1) {
    m_command["parameters"].push_back(60);
  }

  m_loading = true;
  buildFields();
  m_table->clearRows();
  for (size_t i = 0; i < m_fields.size(); ++i) {
    m_table->addRow({"", ""});
  }

  m_table->setSelectedRow(row);
  m_loading = false;
  updateFields();
  validateFields();
  validate();
  if (direct) {
    m_table->setFocused(true);
    useForm(true);
  }
}

std::string_view EventCommandDialog::dialogue() const {
  return isScrolling() ? m_scrollText->text() : m_message->text();
}

bool EventCommandDialog::isScript() const {
  return m_mode == Mode::Text && (m_code == std::to_underlying(EventCode::Script) || m_code == std::to_underlying(EventCode::Next_Script));
}

void EventCommandDialog::previewScript() {
  if (!isOpen() || m_loading || m_initial || !isScript() || m_window.isOpen() || (m_plugin && m_plugin->isOpen()) || !m_body->isVisible()) {
    return;
  }

  if (!m_scriptPreview) {
    m_scriptPreview = std::make_unique<ScriptPreviewDialog>();
    m_scriptPreview->locationRequested.connect([this](int line, int column) {
      m_body->goToLocation(static_cast<std::size_t>(line), static_cast<std::size_t>(column));
    });
  }

  if (m_scriptPreview->isOpen()) {
    return;
  }

  if (!m_scriptPreview->ready()) {
    m_status->setText(glacier::tr("Could not load the script preview layout."));
    return;
  }

  // The current draft is the entire input. Preview never commits an event edit.
  constexpr int width = 816;
  constexpr int height = 624;
  const auto version = m_mz ? ScriptPreview::Version::MZ : ScriptPreview::Version::MV;
  m_body->hideCompletion();
  auto result = ScriptPreview::debug(m_body->text(), version, width, height);
  if (m_scriptPreview->show(std::move(result), version, width, height)) {
    m_body->setFocused(false);
    m_run->setFocused(false);
  }
}

void EventCommandDialog::previewScroll(bool enabled) {
  m_scrollText->setVisible(!enabled);
  m_stage->setVisible(enabled);
  m_preview->setText(enabled ? glacier::tr("Edit") : glacier::tr("Preview…"));
  m_fast = false;
  m_lineStarts.clear();
  if (!enabled) {
    return;
  }

  const auto text = m_scrollText->text();
  m_lineStarts.push_back(0);
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\n') {
      m_lineStarts.push_back(i + 1);
    }
  }

  m_distance = 0;
  m_previousFrame = std::chrono::steady_clock::now();
}

void EventCommandDialog::renderScroll(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  const auto now = std::chrono::steady_clock::now();
  const float delta = std::chrono::duration<float>(now - m_previousFrame).count();
  m_previousFrame = now;
  // MV and MZ advance by half the speed per 60 Hz tick. Fast forward triples it.
  m_distance += delta * 30.f * m_speed->value() * (m_fast && !m_noFast->isChecked() ? 3.f : 1.f);
  const auto box = m_stage->geometry();
  const float line = renderer.measureText("Mg").height + 5;
  if (m_distance > box.height + line * m_lineStarts.size()) {
    previewScroll(false);
    return;
  }

  const auto text = m_scrollText->text();
  float y = box.bottom() - m_distance;
  renderer.pushClipRect(box);
  renderer.drawRectFilled(box, theme.palette.surface, 6);
  size_t first = size_t(glacier::util::max(0.f, (box.y - y) / line));
  y += first * line;
  for (size_t i = first; i < m_lineStarts.size() && y < box.bottom(); ++i, y += line) {
    const size_t end = i + 1 == m_lineStarts.size() ? text.size() : m_lineStarts[i + 1] - 1;
    renderer.drawText({box.x + 8, y}, text.substr(m_lineStarts[i], end - m_lineStarts[i]), theme.palette.textPrimary);
  }

  renderer.popClipRect();
}

EventCommandDialog::~EventCommandDialog() = default;

bool EventCommandDialog::openPlugin(const Json& item, bool fromPicker) {
  if (!m_pluginEditors.open) {
    return false;
  }

  if (!m_plugin) {
    m_plugin = std::make_unique<PluginCommandDialog>();
    m_plugin->finished.connect([this](glacier::DialogCode result) {
      if (result == glacier::DialogCode::Accepted) {
        m_command = m_plugin->command();
        accept();
      } else if (m_plugin->returningToStandard()) {
        m_command = m_plugin->command();
        populate();
      } else if (!m_fromPicker) {
        reject();
      }
    });
  }

  m_fromPicker = fromPicker;
  return m_plugin->open(item, m_pluginEditors.open);
}

void EventCommandDialog::refreshPlugins() {
  using ore::script::CommandEngine;
  m_pluginRow->setVisible(false);
  m_registrations.clear();
  m_commands.clear();
  m_plugins->setItems({});
  m_registered->setItems({});
  if ((m_code != MV_PLUGIN && m_code != MZ_PLUGIN) || !m_pluginEditors.open || !m_pluginEditors.list) {
    return;
  }

  const auto engine = m_code == MV_PLUGIN ? CommandEngine::MV : CommandEngine::MZ;
  m_registrations = m_pluginEditors.list(engine);
  std::erase_if(m_registrations, [engine](const auto& entry) {
    return !entry.supports(engine);
  });
  if (m_registrations.empty()) {
    return;
  }

  std::ranges::sort(m_registrations, [engine](const auto& left, const auto& right) {
    if (engine == CommandEngine::MZ && left.plugin != right.plugin) {
      return left.plugin < right.plugin;
    }

    return std::tie(left.name, left.command) < std::tie(right.name, right.command);
  });

  m_pluginRow->setVisible(true);
  m_pluginGroup->setVisible(engine == CommandEngine::MZ);
  if (engine == CommandEngine::MZ) {
    std::vector<std::string> names;
    int selected = 0;
    for (const auto& entry : m_registrations) {
      if (names.empty() || names.back() != entry.plugin) {
        names.push_back(entry.plugin);
      }

      if (entry.matches(m_command)) {
        selected = static_cast<int>(names.size()) - 1;
      }
    }

    m_plugins->setItems(std::move(names));
    m_plugins->setCurrentIndex(selected);
  }

  refreshCommands();
}

void EventCommandDialog::refreshCommands() {
  m_commands.clear();
  std::vector<std::string> names;
  int selected = 0;
  for (size_t index = 0; index < m_registrations.size(); ++index) {
    const auto& entry = m_registrations.at(index);
    if (m_code == MZ_PLUGIN && entry.plugin != m_plugins->currentText()) {
      continue;
    }

    if (entry.matches(m_command)) {
      selected = static_cast<int>(names.size());
    }

    m_commands.push_back(index);
    names.push_back(entry.name == entry.command ? entry.command : std::format("{} ({})", entry.name, entry.command));
  }

  m_registered->setItems(std::move(names));
  m_registered->setCurrentIndex(selected);
  m_openPlugin->setEnabled(!m_commands.empty());
}

void EventCommandDialog::choosePluginCommand() {
  using ore::script::CommandEngine;
  const int index = m_registered->currentIndex();
  if (index < 0 || static_cast<size_t>(index) >= m_commands.size()) {
    return;
  }

  const auto engine = m_code == MV_PLUGIN ? CommandEngine::MV : CommandEngine::MZ;
  const auto entry = m_registrations.at(m_commands.at(static_cast<size_t>(index)));
  const auto available = m_pluginEditors.list ? m_pluginEditors.list(engine) : std::vector<ore::script::CommandRegistration>{};
  const bool current = std::ranges::any_of(available, [&](const auto& candidate) {
    return candidate.command == entry.command && candidate.plugin == entry.plugin && candidate.name == entry.name && candidate.source.lock() == entry.source.lock();
  });

  if (!current || !openPlugin(entry.draft(m_command, engine), true)) {
    refreshPlugins();
    m_status->setText(glacier::tr("This editor is unavailable. You can still edit the command here."));
  }
}

void EventCommandDialog::open(const Json& command, bool hasElse, std::string dialogue) {
  if (!m_ready) {
    return;
  }

  m_loading = true;
  m_originalScroll = command.is_object() && command.contains("code") && command["code"] == 105 ? std::exchange(dialogue, {}) : std::string{};
  m_scrollText->setText(m_originalScroll);
  if (m_scriptPreview && m_scriptPreview->isOpen()) {
    m_scriptPreview->reject();
  }

  m_message->reset(std::move(dialogue));
  m_batch->setChecked(false);
  m_loading = false;
  m_elseBranch->setChecked(hasElse);
  useForm(false);
  if (m_images.isOpen()) {
    m_images.reject();
  }

  if (m_picker.isOpen()) {
    m_picker.reject();
  }

  if (m_route.isOpen()) {
    m_route.reject();
  }

  m_command = command.is_object() ? command : Json::object();
  auto code = m_command.find("code");
  m_baseline = m_command;
  m_hadElse = hasElse;
  m_code = code != m_command.end() && code->is_number_integer() && *code > 0 && *code <= std::numeric_limits<int>::max() ? code->get<int>() : -1;
  m_initial = code == m_command.end() || *code == 0;
  m_drafts.clear();
  m_conditions.clear();
  m_window.setOpen(false);
  if (m_plugin && m_plugin->isOpen()) {
    m_plugin->setOpen(false);
  }

  setOpen(true);
  if ((m_code == MV_PLUGIN || m_code == MZ_PLUGIN) && openPlugin(m_command, false)) {
    return;
  }

  if (m_initial) {
    if (!m_command.contains("indent")) {
      m_command["indent"] = 0;
    }

    m_window.open(m_mz);
    return;
  }

  populate();
}

void EventCommandDialog::choose(int code) {
  const auto* command = definition(code);
  if (!command) {
    return;
  }

  if (!m_initial && code == m_code) {
    return;
  }

  if (!m_initial) {
    m_drafts[m_code] = m_command;
  }

  useForm(false);
  m_initial = false;
  m_code = code;
  if (const auto it = m_drafts.find(code); it != m_drafts.end()) {
    m_command = it->second;
  } else {
    m_command["code"] = code;
    m_command["parameters"] = command->defaults;
    if (code == 102) {
      m_command["parameters"][0] = Json::array({glacier::tr("Yes"), glacier::tr("No")});
    }

    if (m_mz && code == 232) {
      m_command["parameters"].push_back(0);
    }

    if (m_mz && code == 204) {
      m_command["parameters"].push_back(false);
    }
  }

  if (command->defaults.empty()) {
    accept();
  } else {
    populate();
  }
}

void EventCommandDialog::populate() {
  useForm(false);
  refreshPlugins();
  m_loading = true;
  const Json args = m_command.contains("parameters") ? m_command.at("parameters") : Json::array();
  if (m_code == 205 && args.is_array() && args.size() >= 2 && args[0].is_number_integer() && args[0] >= -1 && args[0] <= std::numeric_limits<int>::max() && args[1].is_object() &&
      (!args[1].contains("list") || args[1]["list"].is_array())) {
    m_loading = false;
    m_route.setMZ(m_mz);
    m_route.open(args[1], args[0].get<int>());
    return;
  }

  const bool branch = m_code == 111 && m_branch->load(args, m_switchSource, m_mz);
  m_branch->setVisible(branch);
  const bool input = m_input->load(m_code, args, m_switchSource);
  m_input->setVisible(input);
  const bool available = input || branch || supported(m_code, args);
  m_mode = input           ? Mode::MessageInput
           : branch        ? Mode::Conditional
           : !available    ? Mode::Fields
           : m_code == 105 ? Mode::Scrolling
           : m_code == 101 ? Mode::Message
           : m_code == 122 ? Mode::Variables
           : m_code == 121 ? Mode::Switches
           : m_code == 123 ? Mode::SelfSwitch
           : m_code == 124 ? Mode::Timer
           : m_code == 230 ? Mode::Wait
                           : Mode::Text;
  m_fields.clear();
  m_table->setEnabled(true);
  m_options->setVisible(false);
  m_table->clearRows();
  if (!available) {
    buildFields();
  }

  m_table->setVisible(m_fields.size() > 1);
  for (size_t i = 0; i < m_fields.size(); ++i) {
    m_table->addRow({"", ""});
  }

  m_chooseImage->setVisible(args.is_array() && ((m_code == 283 && args.size() >= 2 && args[0].is_string() && args[1].is_string()) || (m_code == 284 && !args.empty() && args[0].is_string()) ||
                                                (m_code == 231 && args.size() >= 2 && args[1].is_string())));
  const bool message = m_mode == Mode::Message;
  m_scrollGroup->setVisible(isScrolling());
  m_speedGroup->setVisible(isScrolling());
  m_noFast->setVisible(isScrolling());
  if (isScrolling()) {
    m_speed->setValue(args[0].get<int>());
    m_noFast->setChecked(args[1].get<bool>());
    previewScroll(false);
  }

  m_message->setVisible(message);
  m_batch->setVisible(message);
  if (message) {
    m_message->load(args, m_mz);
  }

  m_body->setVisible(m_mode == Mode::Text);
  m_bodyLabel->setVisible(false);
  m_body->setLineNumbersVisible(isScript());
  m_run->setVisible(isScript());
  if (isScript()) {
    ore::script::configureGameScript(*m_body, m_mz);
  } else {
    m_body->setLanguage({});
  }

  if (m_body->isVisible()) {
    m_body->setText(args[0].get<std::string>());
  }

  const bool switches = m_mode == Mode::Switches;
  const bool variables = m_mode == Mode::Variables;
  m_variables->setVisible(variables);
  if (variables) {
    m_variables->load(args, m_switchSource != nullptr, m_mz);
  }

  m_waitRow->setVisible(m_mode == Mode::Wait);
  if (m_mode == Mode::Wait) {
    m_frames->setValue(args[0].get<int>());
  }

  m_switchTargets->setVisible(switches || variables);
  const bool self = m_mode == Mode::SelfSwitch;
  const bool timer = m_mode == Mode::Timer;
  m_selfTarget->setVisible(self);
  m_operation->setVisible(switches || self);
  if (self) {
    m_letter->setCurrentIndex(args[0].get_ref<const std::string&>()[0] - 'A');
    (args[1] == 0 ? m_on : m_off)->setChecked(true);
  }

  m_timerOperation->setVisible(timer);
  m_timerTime->setVisible(timer);
  if (timer) {
    const int seconds = args.size() > 1 ? args[1].get<int>() : 0;
    (args[0] == 0 ? m_start : m_stop)->setChecked(true);
    m_minutes->setEnabled(args[0] == 0);
    m_seconds->setEnabled(args[0] == 0);
    m_minutes->setValue(seconds / 60);
    m_seconds->setValue(seconds % 60);
  }

  if (switches || variables) {
    m_singleId->setValue(args[0].get<int>());
    m_first->setValue(args[0].get<int>());
    m_last->setValue(args[1].get<int>());
    (args[0] == args[1] ? m_single : m_range)->setChecked(true);
    if (switches) {
      (args[2] == 0 ? m_on : m_off)->setChecked(true);
    }
  }

  m_elseBranch->setVisible(m_code == 111);
  m_valid = true;
  if (m_mode == Mode::Fields) {
    m_table->setSelectedRow(0);
    selectField(m_table->selectedRow());
    validateFields();
  }

  m_loading = false;
  updateSwitches();
  translate();
  for (auto* widget : glacier::FocusChain(*this).tabStops()) {
    widget->setFocused(false);
  }

  if (isScrolling()) {
    m_scrollText->setFocused(true);
  } else if (input) {
    m_input->focusCurrent();
  } else if (branch) {
    m_branch->focusCurrent();
  } else if (message) {
    m_message->focusText();
  } else if (m_table->isVisible()) {
    m_table->setFocused(true);
  } else if (m_options->isVisible()) {
    m_options->setFocused(true);
  } else if (m_body->isVisible()) {
    m_body->setFocused(true);
  } else if (m_mode == Mode::Wait) {
    m_frames->setFocused(true);
  } else if (self) {
    m_letter->setFocused(true);
  } else if (timer) {
    (m_start->isChecked() ? m_start : m_stop)->setFocused(true);
  } else if (switches || variables) {
    (m_single->isChecked() ? m_single : m_range)->setFocused(true);
  } else if (m_chooseAudio->isVisible()) {
    m_chooseAudio->setFocused(true);
  }
}

void EventCommandDialog::edit(std::string_view text) {
  if (m_mode == Mode::Fields) {
    const int row = m_table->selectedRow();
    if (row < 0 || size_t(row) >= m_fields.size()) {
      return;
    }

    const auto& field = m_fields[row];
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
      const char* end = text.data() + text.size();
      const auto [ptr, error] = std::from_chars(text.data(), end, number);
      if (error != std::errc{} || ptr != end || number < field.low || number > field.high) {
        m_valid = false;
        m_error = trNoop("Enter a whole number in the allowed range.");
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
  if (m_initial || m_route.isOpen()) {
    return;
  }

  useForm(false);
  setTitle(caption(m_code));
  m_change->setText(glacier::tr("Change Command…"));
  m_heading->setVisible(category(m_code).has_value() || m_chooseImage->isVisible());
  m_heading->setText(glacier::tr("Audio"));
  if (m_chooseImage->isVisible()) {
    m_heading->setText(m_code == 283 ? glacier::tr("Battle Background") : glacier::tr("Image"));
  }

  m_chooseImage->setText(m_code == 283 ? glacier::tr("Choose Images") : glacier::tr("Choose Image"));
  m_chooseAudio->setText(glacier::tr("Choose Audio"));
  if (m_mode == Mode::Fields) {
    updateFields();
    const auto row = m_table->selectedRow();
    if (row >= 0) {
      const auto& field = m_fields[row];
      auto label = field.key ? field.label : glacier::tr(field.label);
      if (fieldValue(field).is_number_integer() && field.options.empty()) {
        label += std::format("  ({} – {})", field.low, field.high);
      }

      m_bodyLabel->setText(label);
      if (m_options->isVisible()) {
        selectField(row);
      }
    }
  } else if (isMessage()) {
    m_message->translate();
  }

  m_elseBranch->setText(glacier::tr("Create Else Branch"));
  m_framesLabel->setText(glacier::tr("Frames"));
  if (isScrolling()) {
    m_preview->setText(m_stage->isVisible() ? glacier::tr("Edit") : glacier::tr("Preview…"));
  }

  if (m_mode == Mode::MessageInput) {
    m_input->translate();
  }

  if (m_mode == Mode::Conditional) {
    m_branch->translate();
  }

  m_switchTargets->setTitle(m_mode == Mode::Variables ? glacier::tr("Variable") : glacier::tr("Switch"));
  if (m_mode == Mode::Variables) {
    m_variables->translate(m_mz);
  }

  m_buttons[0]->setText(glacier::tr("OK"));
  m_buttons[1]->setText(glacier::tr("Cancel"));
  validate();
}

void EventCommandDialog::validate() {
  if (m_mode == Mode::MessageInput) {
    m_error = m_input->error();
    m_valid = m_error.empty();
  }

  if (isMessage()) {
    m_valid = batchEntry() || !m_message->edited() || !m_message->multiplePages();
    if (!m_valid) {
      m_error = trNoop("Enable Batch Entry to split dialogue every four lines.");
    }
  }

  m_buttons[0]->setEnabled(m_valid);
  m_change->setEnabled(m_mode == Mode::Fields ? m_table->isEnabled() : m_valid);

  const auto args = m_command.find("parameters");
  const auto index = audioIndex(m_code);
  m_chooseAudio->setVisible(category(m_code).has_value());
  m_chooseAudio->setEnabled(m_chooseAudio->isVisible() && m_valid && args != m_command.end() && args->is_array() && args->size() > index && (*args)[index].is_object());
  std::string hint;
  if (!m_valid) {
    hint = m_mode == Mode::Switches ? trNoop("Last switch must be at least the first.") : m_error;
  } else if (m_mode == Mode::Wait) {
    hint = trNoop("60 frames = 1 second");
  } else if (isScript()) {
    hint = trNoop("Press F5 to preview the script.");
  } else if (m_mode == Mode::Text && m_code != 118 && m_code != 119 && m_code != 356) {
    hint = trNoop("Enter starts a new line.");
  }

  if (m_mode == Mode::Fields && m_valid) {
    if (m_chooseAudio->isEnabled()) {
      const auto& audio = (*args)[index];
      const auto name = audio.find("name");
      m_status->setText({});
      m_chooseAudio->setText(name != audio.end() && name->is_string() && !name->get_ref<const std::string&>().empty() ? name->get<std::string>() : glacier::tr("(None)"));
      return;
    }

    if (m_fields.empty()) {
      hint = definition(m_code) && definition(m_code)->defaults.empty() ? trNoop("No settings are required.") : trNoop("Unsupported settings are preserved.");
    }

    if (m_code == 102) {
      hint = trNoop("Choices start at 0. Use −1 for none and −2 for a cancel branch.");
    }
  }

  m_status->setText(hint.empty() ? std::string{} : glacier::tr(hint));
}

void EventCommandDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  if (m_plugin && m_plugin->isOpen()) {
    m_plugin->handle(event, viewport);
    return;
  }

  if (m_plugins->handlePopupEvent(event) || m_registered->handlePopupEvent(event)) {
    return;
  }

  if (m_scriptPreview && m_scriptPreview->isOpen()) {
    m_scriptPreview->handle(event, viewport);
    if (!m_scriptPreview->isOpen()) {
      m_body->setFocused(true);
    }

    return;
  }

  if (m_switchPicker.handle(event) || (m_mode == Mode::MessageInput && !m_window.isOpen() && m_input->handle(event)) || (m_mode == Mode::SelfSwitch && m_letter->handlePopupEvent(event)) ||
      (m_mode == Mode::Conditional && !m_window.isOpen() && m_branch->handle(event)) || (m_mode == Mode::Variables && m_variables->category()->handlePopupEvent(event)) || m_images.handle(event) ||
      (isMessage() && m_message->handlePopup(event))) {
    return;
  }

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

  for (auto& row : m_rows) {
    if (row.combo->handlePopupEvent(event)) {
      return;
    }
  }

  using enum glacier::render::InputEventType;
  if (event.type == KeyFunction && event.matches(glacier::Key::F5) && isScript() && m_body->isFocused()) {
    previewScript();
    return;
  }

  if (isScrolling() && m_stage->isVisible()) {
    if (event.type == KeyEscape) {
      previewScroll(false);
      return;
    }

    if (event.type == MouseDown && event.button == 1 && m_stage->geometry().contains({event.x, event.y})) {
      m_fast = true;
      return;
    }

    if (event.type == MouseUp || event.type == FocusLost || event.type == MouseLeave) {
      m_fast = false;
    }
  }

  if (handleMove(event, viewport) || handleViewScrollBars(event, {m_table, m_options})) {
    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  // The focused script field consumes wheel events regardless of pointer position.
  if (event.type == MouseWheel && glacier::FocusChain(*this).handleEvent(event)) {
    return;
  }

  if (event.type == MouseWheel && (m_table->handleWheel(event.y, m_pointer) || m_options->handleWheel(event.y, m_pointer))) {
    return;
  }

  glacier::FocusChain focus(*this);
  if (event.type == MouseMove) {
    m_pointer = point;
    m_table->handleMouseMove(point);
    m_options->handleMouseMove(point);
    for (auto& row : m_rows) {
      if (row.spin->isVisible()) {
        row.spin->handleMouseMove(point);
      }
    }

    for (auto* spin : {m_frames, m_singleId, m_first, m_last}) {
      spin->handleMouseMove(point);
    }

    for (auto* item : focus.tabStops()) {
      item->setHovered(item->geometry().contains(point));
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    if (auto* button = dynamic_cast<glacier::AbstractButton*>(focus.current())) {
      button->click();
      return;
    }

    if (auto* spin = dynamic_cast<glacier::SpinBox*>(focus.current())) {
      spin->handleClick(point);
      return;
    }

    if (auto* table = dynamic_cast<glacier::TableView*>(focus.current())) {
      table->handleClick(point);
      return;
    }
  }

  if ((event.type == MouseDown && event.button == 1) || event.type == KeySpace || event.type == KeyEnter) {
    if (auto* combo = dynamic_cast<glacier::ComboBox*>(focus.current())) {
      m_pending = combo;
      return;
    }
  }

  if ((event.type == TextInput || event.type == KeyBackspace) && dynamic_cast<glacier::LineEdit*>(focus.current()) && m_form->handleEvent(event)) {
    return;
  }

  if (auto* input = dynamic_cast<glacier::ScriptEditor*>(focus.current()); input && (event.type != KeyTab || input->completionVisible())) {
    if (((isMessage() && m_message->singleLine(input)) || (!m_direct && m_mode == Mode::Fields && m_table->selectedRow() >= 0 && fieldValue(m_fields[m_table->selectedRow()]).is_number_integer())) &&
        event.type == KeyEnter) {
      focus.handleEvent({.type = KeyTab});
      return;
    }

    if (input->handleEvent(event)) {
      return;
    }
  }

  if (event.type != MouseDown && focus.handleEvent(event)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
  } else if (event.type == KeyEnter && m_valid) {
    accept();
  }
}

void EventCommandDialog::layout(glacier::Rect viewport) {
  if (!m_ready) {
    return;
  }

  // The form owns placement. Only the preferred heights of text editors,
  // lists and repeated rows depend on the command and available viewport.
  const float line = glacier::util::max(22.f, glacier::measureDefaultText("Mg").height + 4);
  const float control = glacier::util::max(line + 6, 30.f);
  const float gap = m_form->rootWidget()->layout()->spacing();
  const float padding = 12;
  const auto metrics = m_footer.metrics();
  const float actionWidth = glacier::util::max(metrics.width, glacier::util::max(m_buttons[0]->sizeHint().width, m_buttons[1]->sizeHint().width));
  float width = glacier::util::max(m_change->sizeHint().width + 2 * actionWidth + metrics.spacing + 20, glacier::measureDefaultText(title()).width + 28);
  const float extra = m_elseBranch->isVisible() ? m_elseBranch->sizeHint().width + gap : 0;
  width += extra;
  float labelWidth = 0;
  const auto measure = [&](glacier::Label* label) {
    labelWidth = glacier::util::max(labelWidth, glacier::measureDefaultText(label->text()).width + 8.f);
  };

  if (m_pluginRow->isVisible()) {
    m_pluginRow->setFixedHeight(control + SELECTOR_HEADER);
    const float fields = m_code == MV_PLUGIN ? MV_SELECTOR_WIDTH : MZ_SELECTOR_WIDTH;
    width = glacier::util::max(width, fields + m_openPlugin->sizeHint().width + (2 * gap));
  }

  const float input = glacier::util::max(line + 12, 38.f);
  const float footerHeight = glacier::util::max(control, metrics.height);
  float bodyHeight = input;
  if (isScrolling()) {
    width = glacier::util::max(510.f, width + m_noFast->sizeHint().width + gap);
    m_scrollGroup->setFixedHeight(glacier::util::max(200.f, 7 * line + 50));
    m_speedGroup->setFixedHeight(control + 36);
  } else if (isMessage()) {
    width = glacier::util::max(620.f, width + m_batch->sizeHint().width + gap);
    m_message->setFixedHeight(glacier::util::max(268.f, 6 * line + 3 * control + 4 * gap));
  } else if (m_mode == Mode::Text) {
    const bool script = isScript();
    const bool single = m_code == 118 || m_code == 119 || m_code == MV_PLUGIN;
    int minLines = 4;
    float minWidth = 440.F;
    if (script) {
      minLines = 16;
      minWidth = 760.F;
    } else if (single) {
      minLines = 1;
      minWidth = 400.F;
    } else if (m_code == 108 || m_code == 408) {
      minLines = 6;
      minWidth = 400.F;
    }

    const int count = 1 + static_cast<int>(std::ranges::count(m_body->text(), '\n'));
    const int lines = glacier::util::clamp(count, minLines, script ? 24 : 16);
    width = glacier::util::max(width, minWidth);
    bodyHeight = input + (lines - 1) * line;
  } else if (m_mode == Mode::Fields) {
    if (m_heading->isVisible()) {
      measure(m_heading);
    }

    // Prefer the direct MV-style controls. Long forms retain the scrollable
    // field list when the viewport cannot fit the whole form at readable size.
    float formHeight = TITLE_BAR_HEIGHT + 2 * padding + footerHeight + gap;
    if (m_pluginRow->isVisible()) {
      formHeight += control + SELECTOR_HEADER + gap;
    }

    if (!m_status->text().empty()) {
      formHeight += line + gap;
    }

    if (m_chooseAudio->isVisible() || m_chooseImage->isVisible()) {
      formHeight += control + gap;
    }

    bool direct = !m_fields.empty() && m_fields.size() <= 13 && m_table->isEnabled();
    for (const auto& field : m_fields) {
      const auto& value = fieldValue(field);
      if (value.is_array() || (value.is_number_integer() && (value < field.low || value > field.high) && field.options.empty())) {
        direct = false;
      }

      formHeight += gap + (value.is_string() ? input : control);
    }

    useForm(direct && formHeight <= viewport.height);
    if (m_direct) {
      for (size_t i = 0; i < m_fields.size(); ++i) {
        auto& row = m_rows[i];
        if (row.active == row.check) {
          width = glacier::util::max(width, row.check->sizeHint().width);

        } else {
          measure(row.label);
          if (row.active == row.combo) {
            width = glacier::util::max(width, labelWidth + row.combo->sizeHint().width + gap);
          }
        }
      }
    }

    if (m_table->isVisible()) {
      width = glacier::util::max(width, 458.f);
    }

    if (m_bodyLabel->isVisible()) {
      width = glacier::util::max(width, m_bodyLabel->sizeHint().width);
      if (m_body->isVisible() && m_table->selectedRow() >= 0) {
        const auto& field = m_fields[m_table->selectedRow()];
        const auto& value = fieldValue(field);
        const int minimum = value.is_array() || field.label == "Script" ? 6 : m_code == 325 ? 3 : 1;
        bodyHeight = input + (glacier::util::clamp(1 + int(std::ranges::count(m_body->text(), '\n')), minimum, 10) - 1) * line;
      }
    }
  }

  if (m_mode == Mode::Wait) {
    measure(m_framesLabel);
  }

  if (m_mode == Mode::MessageInput) {
    if (m_code == 102) {
      width = glacier::util::max(width, 660.f);
    }

    m_input->setFixedHeight(m_code == 102 ? 320.f : 138.f);
  }

  if (m_mode == Mode::Conditional) {
    width = glacier::util::max(width, 510.f);
    m_branch->setFixedHeight(glacier::util::max(350.f, 8 * control + 94));
  }

  if (m_mode == Mode::Switches || m_mode == Mode::Variables) {
    if (m_mode == Mode::Variables) {
      width = glacier::util::max(width, 460.f);
      m_variables->setFixedHeight(glacier::util::clamp(viewport.height - 2 * padding - TITLE_BAR_HEIGHT - footerHeight - 2 * control - 98, 285.f, 365.f));
    }

    m_switchTargets->setFixedHeight(2 * control + 42);
  }

  for (auto* group : {m_operation, m_timerOperation, m_timerTime, m_selfTarget}) {
    if (group->isVisible()) {
      group->setFixedHeight(control + 34);
    }
  }

  m_status->setVisible(!m_status->text().empty());
  if (m_status->isVisible()) {
    width = glacier::util::max(width, m_status->sizeHint().width);
  }

  m_bodyRow->setVisible(m_body->isVisible());
  m_assetRow->setVisible(m_heading->isVisible());
  m_fieldRows->setVisible(m_direct);
  if (labelWidth > 0) {
    width = glacier::util::max(width, labelWidth + 164);
  }

  const float label = glacier::util::min(labelWidth, glacier::util::max(0.f, viewport.width - 2 * padding) * .62f);
  m_heading->setFixedWidth(label);
  m_framesLabel->setFixedWidth(label);
  if (m_direct) {
    float rowsHeight = 0;
    for (size_t i = 0; i < m_fields.size(); ++i) {
      auto& row = m_rows[i];
      row.label->setFixedWidth(label);
      const float h = row.active == row.text ? input : control;
      row.form->setFixedHeight(h);
      rowsHeight += h + (i ? gap : 0);
    }

    m_fieldRows->setFixedHeight(rowsHeight);
  }

  m_assetRow->setFixedHeight(control);
  m_waitRow->setFixedHeight(control);
  m_bodyLabel->setFixedHeight(line);
  m_status->setFixedHeight(line);
  m_buttonRow->setFixedHeight(footerHeight);
  // Scrollable rows yield space first on smaller displays.
  float extraHeight = 0;
  const auto flexible = [&](glacier::Widget* widget, float preferred, float minimum) {
    if (widget->isVisible()) {
      extraHeight += glacier::util::max(0.f, preferred - minimum);
    }

    widget->setMinimumSize({0, glacier::util::min(minimum, preferred)});
    widget->setMaximumSize({100000, preferred});
  };

  flexible(m_table, m_table->rowHeight() * glacier::util::min(9, m_table->rowCount()) + 4, input);
  flexible(m_options, m_options->rowHeight() * glacier::util::min(6, m_options->count()) + 4, input);
  flexible(m_bodyRow, bodyHeight, input);
  const float height = m_form->minimumSizeHint().height + extraHeight;
  layoutIn(viewport, {glacier::util::min(width, 760.f) + 2 * padding, TITLE_BAR_HEIGHT + height + 2 * padding});
  m_form->setGeometry(contentsRect().inset(glacier::Margins::uniform(padding)));
  m_footer.layout(m_buttonRow->geometry(), m_buttons, {m_elseBranch, m_batch, m_noFast, m_change, m_run});
}

void EventCommandDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_scriptPreview && m_scriptPreview->isOpen()) {
    m_scriptPreview->render(renderer, theme);
    return;
  }

  if (m_route.isOpen()) {
    m_route.render(renderer, theme);
    return;
  }

  if (m_plugin && m_plugin->isOpen()) {
    m_plugin->render(renderer, theme);
    return;
  }

  if (m_window.isOpen()) {
    m_window.render(renderer, theme);
    return;
  }

  const auto viewport = renderer.currentClipRect();
  layout(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, m_command != m_baseline || (isScrolling() && dialogue() != m_originalScroll) || (isMessage() && (m_message->edited() || (batchEntry() && m_message->multiplePages()))) ||
                              (m_code == 111 && wantsElseBranch() != m_hadElse));
  glacier::Dialog::render(renderer, theme);
  if (isScrolling() && m_stage->isVisible()) {
    renderScroll(renderer, theme);
  }

  if (auto* combo = std::exchange(m_pending, nullptr)) {
    combo->showPopup(renderer);
  }

  for (size_t i = 0; i < m_rows.size(); ++i) {
    auto* combo = m_rows[i].combo;
    if (combo->isVisible()) {
      combo->pollPopupEvents();
      combo->renderPopup(renderer, theme);
    }
  }

  if (m_pluginRow->isVisible()) {
    for (auto* combo : {m_plugins, m_registered}) {
      combo->pollPopupEvents();
      combo->renderPopup(renderer, theme);
    }
  }

  if (isMessage()) {
    m_message->renderPopups(renderer, theme);
  }

  if (m_mode == Mode::Variables) {
    m_variables->category()->pollPopupEvents();
    m_variables->category()->renderPopup(renderer, theme);
  }

  if (m_mode == Mode::Conditional) {
    m_branch->renderPopups(renderer, theme);
  }

  if (m_mode == Mode::SelfSwitch) {
    m_letter->pollPopupEvents();
    m_letter->renderPopup(renderer, theme);
  }

  if (m_mode == Mode::MessageInput) {
    m_input->renderPopups(renderer, theme);
  }

  m_switchPicker.render(renderer, theme);
  m_images.render(renderer, theme);
  m_picker.render(renderer, theme);
}
} // namespace editor
