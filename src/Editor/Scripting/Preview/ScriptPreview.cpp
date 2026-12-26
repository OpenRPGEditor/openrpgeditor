#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "Editor/Scripting/Preview/PreviewGameState.hpp"

// QuickJS-NG v0.18.0 (MIT, QuickJS-NG.LICENSE). Use only the engine API.
#include <quickjs.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
using Command = ScriptPreview::Command;
using Kind = Command::Kind;
using Clock = std::chrono::steady_clock;
using Json = nlohmann::json;

std::weak_ptr<const PreviewGameState>& observedGame() {
  static thread_local std::weak_ptr<const PreviewGameState> game;
  return game;
}

constexpr std::size_t HEAP_LIMIT = std::size_t{8} * 1024 * 1024;
constexpr std::size_t STACK_LIMIT = std::size_t{256} * 1024;
constexpr unsigned MAX_INTERRUPTS = 128;
constexpr auto TIME_LIMIT = std::chrono::milliseconds(100);
constexpr double COORDINATE_LIMIT = 32768;

struct Method {
  const char* name;
  Kind kind;
  int minimum;
  int maximum;
};

constexpr std::array METHODS{
    Method{.name = "clear", .kind = Kind::Clear, .minimum = 0, .maximum = 0},           Method{.name = "beginFill", .kind = Kind::BeginFill, .minimum = 0, .maximum = 2},
    Method{.name = "endFill", .kind = Kind::EndFill, .minimum = 0, .maximum = 0},       Method{.name = "lineStyle", .kind = Kind::LineStyle, .minimum = 0, .maximum = 3},
    Method{.name = "drawRect", .kind = Kind::DrawRect, .minimum = 4, .maximum = 4},     Method{.name = "drawRoundedRect", .kind = Kind::DrawRoundedRect, .minimum = 4, .maximum = 5},
    Method{.name = "drawCircle", .kind = Kind::DrawCircle, .minimum = 3, .maximum = 3}, Method{.name = "drawEllipse", .kind = Kind::DrawEllipse, .minimum = 4, .maximum = 4},
    Method{.name = "moveTo", .kind = Kind::MoveTo, .minimum = 2, .maximum = 2},         Method{.name = "lineTo", .kind = Kind::LineTo, .minimum = 2, .maximum = 2},
    Method{.name = "closePath", .kind = Kind::ClosePath, .minimum = 0, .maximum = 0},
};

class Value final {
public:
  Value(JSContext* context, JSValue value)
  : m_context(context)
  , m_value(value) {}

  explicit Value(JSContext* context)
  : Value(context, JS_NewObject(context)) {}

  ~Value() {
    JS_FreeValue(m_context, m_value);
  }

  Value(const Value&) = delete;
  Value& operator=(const Value&) = delete;
  Value(Value&&) = delete;
  Value& operator=(Value&&) = delete;

  [[nodiscard]] JSValue get() const {
    return m_value;
  }

  [[nodiscard]] JSValue copy() const {
    return JS_DupValue(m_context, m_value);
  }

  // JS_SetPropertyStr consumes the new reference on success and failure.
  [[nodiscard]] bool put(const char* name, JSValue value) const {
    if (JS_IsException(m_value) || JS_IsException(value)) {
      JS_FreeValue(m_context, value);
      return false;
    }

    return JS_SetPropertyStr(m_context, m_value, name, value) > 0;
  }

private:
  JSContext* m_context;
  JSValue m_value;
};

// Retain the built-in reader before the snippet can replace Error.prototype.
JSValue stackReader(JSContext* context) {
  const Value error(context, JS_NewError(context));
  if (JS_IsException(error.get())) {
    return JS_EXCEPTION;
  }

  const Value prototype(context, JS_GetPrototype(context, error.get()));
  if (JS_IsException(prototype.get())) {
    return JS_EXCEPTION;
  }

  JSPropertyDescriptor descriptor{};
  const auto atom = JS_NewAtom(context, "stack");
  const int found = JS_GetOwnProperty(context, &descriptor, prototype.get(), atom);
  JS_FreeAtom(context, atom);
  if (found != 1) {
    return JS_UNDEFINED;
  }

  JS_FreeValue(context, descriptor.value);
  JS_FreeValue(context, descriptor.setter);
  return descriptor.getter;
}

struct Session {
  explicit Session(JSContext* context)
  : graphics(context)
  , window(context)
  , nw(context)
  , readStack(context, stackReader(context)) {}

  Value graphics;
  Value window;
  Value nw;
  Value readStack;
  std::shared_ptr<const PreviewGameState> game;
  JSClassID textClass{};
  std::size_t textBytes{};
  ScriptPreview::Result result;
  Clock::time_point deadline;
  unsigned interrupts{};
  std::uint32_t seed{1};
  bool interrupted{};
  bool debugging{};
};

Session& session(JSContext* context) {
  return *static_cast<Session*>(JS_GetContextOpaque(context));
}

int interrupt(JSContext* /*context*/, void* opaque) {
  auto& state = *static_cast<Session*>(opaque);
  state.interrupted = state.interrupted || ++state.interrupts > MAX_INTERRUPTS || Clock::now() >= state.deadline;
  return state.interrupted ? 1 : 0;
}

JSValue limit(JSContext* context, const char* message) {
  // Do not accept truncated output if a script catches the exception.
  session(context).result.error = message;
  return JS_ThrowRangeError(context, "%s", message);
}

bool extent(double value) {
  return value >= 0 && value <= COORDINATE_LIMIT;
}

bool decode(Command& command, std::span<const double> args) {
  if (command.kind == Kind::BeginFill || command.kind == Kind::LineStyle) {
    if (command.kind == Kind::LineStyle && !args.empty()) {
      if (!extent(args.front())) {
        return false;
      }

      command.width = static_cast<float>(args.front());
      args = args.subspan(1);
    }

    const double color = args.empty() ? 0 : args.front();
    const double alpha = args.size() < 2 ? 1 : args.back();
    if (color < 0 || color > 0xffffff || color != std::trunc(color) || alpha < 0 || alpha > 1) {
      return false;
    }

    command.color = static_cast<std::uint32_t>(color);
    command.alpha = static_cast<float>(alpha);
    return true;
  }

  if (args.empty()) {
    return true;
  }

  if (args.size() < 2 || std::abs(args.front()) > COORDINATE_LIMIT || std::abs(args.subspan(1).front()) > COORDINATE_LIMIT) {
    return false;
  }

  command.x = static_cast<float>(args.front());
  command.y = static_cast<float>(args.subspan(1).front());
  const auto dimensions = args.subspan(2);
  if (command.kind == Kind::DrawCircle) {
    if (dimensions.empty() || !extent(dimensions.front())) {
      return false;
    }

    command.radius = static_cast<float>(dimensions.front());
  } else if (dimensions.size() >= 2) {
    const auto width = dimensions.front();
    const auto height = dimensions.subspan(1).front();
    if (!extent(width) || !extent(height)) {
      return false;
    }

    command.width = static_cast<float>(width);
    command.height = static_cast<float>(height);
    if (command.kind == Kind::DrawRoundedRect) {
      const double radius = dimensions.size() == 3 ? dimensions.back() : 20;
      if (!extent(radius)) {
        return false;
      }

      command.radius = static_cast<float>(radius);
    }
  }

  return true;
}

JSValue record(JSContext* context, JSValueConst receiver, int count, JSValueConst* values, int index) {
  auto& state = session(context);
  const auto& method = METHODS.at(static_cast<std::size_t>(index));
  if (!JS_IsStrictEqual(context, receiver, state.graphics.get()) || count < method.minimum || count > method.maximum) {
    return JS_ThrowTypeError(context, "Invalid receiver or argument count for PIXI.Graphics.%s", method.name);
  }

  if (state.result.commands.size() >= ScriptPreview::MAX_COMMANDS) {
    return limit(context, "Too many graphics commands");
  }

  std::array<double, 5> numbers{};
  const auto args = std::span(values, static_cast<std::size_t>(count));
  std::size_t position{};
  for (const auto arg : args) {
    auto& number = numbers.at(position++);
    if (!JS_IsNumber(arg) || JS_ToFloat64(context, &number, arg) < 0 || !std::isfinite(number)) {
      return JS_ThrowTypeError(context, "Expected finite numbers for PIXI.Graphics.%s", method.name);
    }
  }

  Command command{.kind = method.kind};
  if (!decode(command, std::span(numbers).first(args.size()))) {
    return JS_ThrowRangeError(context, "Invalid size, color, alpha or coordinate for PIXI.Graphics.%s", method.name);
  }

  state.result.commands.push_back(command);
  return state.graphics.copy();
}

JSValue graphics(JSContext* context, [[maybe_unused]] JSValueConst receiver, [[maybe_unused]] int count, [[maybe_unused]] JSValueConst* values) {
  return session(context).graphics.copy();
}

JSValue position(JSContext* context, JSValueConst receiver, int count, JSValueConst* values) {
  if (!JS_IsObject(receiver) || count < 1 || count > 2) {
    return JS_ThrowTypeError(context, "Expected position.set(x, y)");
  }

  const auto args = std::span(values, static_cast<std::size_t>(count));
  if (!JS_IsNumber(args.front()) || !JS_IsNumber(args.back())) {
    return JS_ThrowTypeError(context, "Expected numeric coordinates");
  }

  if (JS_DefinePropertyValueStr(context, receiver, "x", JS_DupValue(context, args.front()), JS_PROP_C_W_E | JS_PROP_THROW) < 0 ||
      JS_DefinePropertyValueStr(context, receiver, "y", JS_DupValue(context, args.back()), JS_PROP_C_W_E | JS_PROP_THROW) < 0) {
    return JS_EXCEPTION;
  }

  return JS_DupValue(context, receiver);
}

JSValue createText(JSContext* context, [[maybe_unused]] JSValueConst receiver, int count, JSValueConst* values) {
  const auto args = std::span(values, static_cast<std::size_t>(count));
  if (args.empty() || args.size() > 2 || !JS_IsString(args.front()) || (args.size() == 2 && !JS_IsObject(args.back()))) {
    return JS_ThrowTypeError(context, "Expected new PIXI.Text(text, style)");
  }

  const Value label(context, JS_NewObjectClass(context, session(context).textClass));
  const Value point(context);
  if (!point.put("x", JS_NewInt32(context, 0)) || !point.put("y", JS_NewInt32(context, 0)) || !point.put("set", JS_NewCFunction(context, position, "set", 2)) || !label.put("position", point.copy()) ||
      !label.put("text", JS_DupValue(context, args.front())) || !label.put("style", args.size() == 2 ? JS_DupValue(context, args.back()) : JS_NewObject(context))) {
    return JS_EXCEPTION;
  }

  return label.copy();
}

JSValue recordText(JSContext* context, JSValueConst label);

JSValue addChild(JSContext* context, [[maybe_unused]] JSValueConst receiver, int count, JSValueConst* values) {
  if (count == 1 && JS_IsObject(*values) && JS_GetClassID(*values) == session(context).textClass) {
    return recordText(context, *values);
  }

  if (count != 1 || !JS_IsStrictEqual(context, *values, session(context).graphics.get())) {
    return JS_ThrowTypeError(context, "Only the preview graphics surface or PIXI.Text can be attached");
  }

  return session(context).graphics.copy();
}

JSValue window(JSContext* context, [[maybe_unused]] JSValueConst receiver, [[maybe_unused]] int count, [[maybe_unused]] JSValueConst* values) {
  return session(context).window.copy();
}

JSValue requireStub(JSContext* context, [[maybe_unused]] JSValueConst receiver, int count, JSValueConst* values) {
  const Value name(context, JS_NewString(context, "nw.gui"));
  if (count == 1 && JS_IsStrictEqual(context, *values, name.get())) {
    return session(context).nw.copy();
  }

  return JS_ThrowTypeError(context, "Only the inert nw.gui stub is available");
}

JSValue randomValue(JSContext* context, [[maybe_unused]] JSValueConst receiver, [[maybe_unused]] int count, [[maybe_unused]] JSValueConst* values) {
  // Match repeated runs of the same input, including procedurally drawn examples.
  auto& seed = session(context).seed;
  seed = (seed * 1664525U) + 1013904223U;
  return JS_NewFloat64(context, static_cast<double>(seed) / 4294967296.0);
}

bool append(JSContext* context, JSValueConst value, std::string& message) {
  std::size_t length{};
  const auto* bytes = JS_ToCStringLen(context, &length, value);
  if (bytes == nullptr) {
    return false;
  }

  const bool fits = length <= ScriptPreview::MAX_MESSAGE_BYTES - message.size();
  if (fits) {
    message.append(bytes, length);
  }

  JS_FreeCString(context, bytes);
  return fits;
}

// Snapshot own data fields only. A getter on the style or position must not
// run reentrant JavaScript while the recorder checks output limits.
JSValue dataField(JSContext* context, JSValueConst object, const char* name) {
  if (!JS_IsObject(object)) {
    return JS_UNDEFINED;
  }

  const auto atom = JS_NewAtom(context, name);
  if (atom == JS_ATOM_NULL) {
    return JS_EXCEPTION;
  }

  JSPropertyDescriptor property{};
  const int found = JS_GetOwnProperty(context, &property, object, atom);
  JS_FreeAtom(context, atom);
  if (found <= 0) {
    return found < 0 ? JS_EXCEPTION : JS_UNDEFINED;
  }

  JS_FreeValue(context, property.getter);
  JS_FreeValue(context, property.setter);
  if ((static_cast<unsigned>(property.flags) & static_cast<unsigned>(JS_PROP_GETSET)) != 0U) {
    JS_FreeValue(context, property.value);
    return JS_ThrowTypeError(context, "Expected plain PIXI.Text data fields");
  }

  return property.value;
}

bool coordinate(JSContext* context, JSValueConst label, JSValueConst point, const char* name, float& result) {
  const Value direct(context, dataField(context, label, name));
  const Value value(context, JS_IsUndefined(direct.get()) ? dataField(context, point, name) : direct.copy());
  if (JS_IsUndefined(value.get())) {
    return true;
  }

  double number{};
  if (!JS_IsNumber(value.get()) || JS_ToFloat64(context, &number, value.get()) < 0 || !std::isfinite(number) || std::abs(number) > COORDINATE_LIMIT) {
    return false;
  }

  result = static_cast<float>(number);
  return true;
}

bool textColor(JSContext* context, JSValueConst style, std::uint32_t& color) {
  const Value fill(context, dataField(context, style, "fill"));
  if (JS_IsUndefined(fill.get())) {
    return true;
  }

  if (JS_IsString(fill.get())) {
    std::string hex;
    if (!append(context, fill.get(), hex) || hex.size() != 7 || hex.front() != '#') {
      return false;
    }

    const auto [end, status] = std::from_chars(hex.data() + 1, hex.data() + hex.size(), color, 16);
    return status == std::errc{} && end == hex.data() + hex.size();
  }

  double number{};
  if (!JS_IsNumber(fill.get()) || JS_ToFloat64(context, &number, fill.get()) < 0 || !std::isfinite(number) || number < 0 || number > 0xffffff || std::trunc(number) != number) {
    return false;
  }

  color = static_cast<std::uint32_t>(number);
  return true;
}

JSValue recordText(JSContext* context, JSValueConst label) {
  auto& state = session(context);
  if (state.result.commands.size() >= ScriptPreview::MAX_COMMANDS) {
    return limit(context, "Too many graphics commands");
  }

  Command command{.kind = Kind::Text};
  const Value text(context, dataField(context, label, "text"));
  const Value style(context, dataField(context, label, "style"));
  const Value point(context, dataField(context, label, "position"));
  if (!JS_IsString(text.get()) || !JS_IsObject(style.get()) || !JS_IsObject(point.get()) || !coordinate(context, label, point.get(), "x", command.x) ||
      !coordinate(context, label, point.get(), "y", command.y) || !textColor(context, style.get(), command.color)) {
    return JS_ThrowTypeError(context, "Invalid PIXI.Text text, position or fill");
  }

  if (!append(context, text.get(), command.text) || command.text.size() > ScriptPreview::MAX_TEXT_BYTES - state.textBytes) {
    return limit(context, "Too much preview text");
  }

  state.textBytes += command.text.size();
  state.result.commands.push_back(std::move(command));
  return JS_DupValue(context, label);
}

JSValue logMessage(JSContext* context, [[maybe_unused]] JSValueConst receiver, int count, JSValueConst* values) {
  auto& messages = session(context).result.messages;
  if (messages.size() >= ScriptPreview::MAX_MESSAGES || count > 32) {
    return limit(context, "Too many console messages or arguments");
  }

  std::string message;
  for (const auto value : std::span(values, static_cast<std::size_t>(count))) {
    if (!JS_IsString(value) && !JS_IsNumber(value) && !JS_IsBool(value) && !JS_IsNull(value) && !JS_IsUndefined(value)) {
      return JS_ThrowTypeError(context, "Console arguments must be primitive values");
    }

    if (!message.empty()) {
      message += ' ';
    }

    if (message.size() > ScriptPreview::MAX_MESSAGE_BYTES || !append(context, value, message)) {
      return limit(context, "Console message too long");
    }
  }

  messages.push_back(std::move(message));
  return JS_UNDEFINED;
}

bool inspect(Session& state, std::string group, std::string name, std::string value) {
  auto& rows = state.result.inspections;
  if (name.size() > ScriptPreview::MAX_MESSAGE_BYTES || value.size() > ScriptPreview::MAX_MESSAGE_BYTES) {
    return false;
  }

  const auto existing = std::ranges::find_if(rows, [&](const auto& row) {
    return row.group == group && row.name == name;
  });

  if (existing != rows.end()) {
    existing->value = std::move(value);
    return true;
  }

  if (rows.size() == ScriptPreview::MAX_INSPECTIONS) {
    return false;
  }

  rows.push_back({.group = std::move(group), .name = std::move(name), .value = std::move(value)});
  return true;
}

JSValue watch(JSContext* context, [[maybe_unused]] JSValueConst receiver, int count, JSValueConst* values) {
  const std::span<JSValueConst> args(values, static_cast<std::size_t>(count));
  if (count != 2 || !JS_IsString(args.front()) || JS_IsObject(args.back()) || JS_IsSymbol(args.back())) {
    return JS_ThrowTypeError(context, "Use debug.inspect(name, value) with a string name and a primitive value");
  }

  std::string name;
  std::string value;
  if (!append(context, args.front(), name) || !append(context, args.back(), value) || !inspect(session(context), "Watch", std::move(name), std::move(value))) {
    return limit(context, "Preview inspection limit exceeded");
  }

  return JS_DupValue(context, args.back());
}

JSValue breakpoint(JSContext* context, [[maybe_unused]] JSValueConst receiver, [[maybe_unused]] int count, [[maybe_unused]] JSValueConst* values) {
  const auto error = JS_NewError(context);
  if (JS_IsException(error)) {
    return JS_EXCEPTION;
  }

  // A preview ends at the breakpoint. A new run starts with a fresh VM.
  JS_SetUncatchableError(context, error);
  session(context).result.stopped = true;
  return JS_Throw(context, error);
}

// Bound nested play-test values before serializing. Inspector values may be
// arbitrary JSON, including objects stored in nominal switch slots.
bool withinBudget(const Json& value, std::size_t& remaining, unsigned depth) {
  if (depth > 16 || remaining < 1) {
    return false;
  }

  --remaining;
  if (value.is_string()) {
    const auto length = value.get_ref<const std::string&>().size();
    if (length > remaining) {
      return false;
    }

    remaining -= length;
  } else if (value.is_structured()) {
    for (auto iter = value.begin(); iter != value.end(); ++iter) {
      if (value.is_object()) {
        if (iter.key().size() > remaining) {
          return false;
        }

        remaining -= iter.key().size();
      }

      if (!withinBudget(*iter, remaining, depth + 1)) {
        return false;
      }
    }
  }

  return !value.is_discarded() && !value.is_binary();
}

JSValue gameValue(JSContext* context, [[maybe_unused]] JSValueConst receiver, int count, JSValueConst* values, int index) {
  auto& state = session(context);
  double number{};
  if (!state.game || count != 1 || !JS_IsNumber(*values) || JS_ToFloat64(context, &number, *values) != 0 || !std::isfinite(number) || std::trunc(number) != number || number < 0 || number >= 100000) {
    return JS_ThrowRangeError(context, "Expected a switch or variable identifier");
  }

  const auto slot = static_cast<std::size_t>(number);
  const auto& entries = state.game->values.at(static_cast<std::size_t>(index));
  std::string encoded = index == 0 ? "false" : "0";
  if (entries.is_array() && slot < entries.size() && !entries.at(slot).is_null()) {
    const auto& entry = entries.at(slot);
    auto budget = ScriptPreview::MAX_TEXT_BYTES;
    if (!withinBudget(entry, budget, 0)) {
      return limit(context, "Play-test value is too large for preview");
    }

    encoded = entry.dump(-1, ' ', false, Json::error_handler_t::replace);
  }

  if (encoded.size() > ScriptPreview::MAX_TEXT_BYTES ||
      !inspect(state, index == 0 ? "Switches" : "Variables", std::to_string(slot), encoded.size() > ScriptPreview::MAX_MESSAGE_BYTES ? "[…]" : encoded)) {
    return limit(context, "Preview inspection limit exceeded");
  }

  return JS_ParseJSON(context, encoded.c_str(), encoded.size(), "snapshot.json");
}

const Json& member(const Json& object, const char* name) {
  static const Json empty;
  const auto found = object.find(name);
  return found == object.end() ? empty : *found;
}

double metric(const Json& object, const char* name) {
  const auto& value = member(object, name);
  return value.is_number() ? value.get<double>() : 0;
}

struct GameMethod {
  const char* owner;
  const char* name;
  const char* key;
};

constexpr std::array GAME_METHODS{
    GameMethod{.owner = "$gameMap", .name = "mapId", .key = "mapId"},
    GameMethod{.owner = "$gameParty", .name = "gold", .key = "gold"},
    GameMethod{.owner = "$gameSystem", .name = "playtime", .key = "playtime"},
    GameMethod{.owner = "$gamePlayer", .name = "direction", .key = "direction"},
};

double gameMetric(const PreviewGameState& game, const GameMethod& method) {
  const bool player = std::string_view(method.owner) == "$gamePlayer";
  return metric(player ? member(game.summary, "player") : game.summary, method.key);
}

JSValue readMetric(JSContext* context, [[maybe_unused]] JSValueConst receiver, [[maybe_unused]] int count, [[maybe_unused]] JSValueConst* values, int index) {
  return JS_NewFloat64(context, gameMetric(*session(context).game, GAME_METHODS.at(static_cast<std::size_t>(index))));
}

JSValue eventById(JSContext* context, JSValueConst receiver, int count, JSValueConst* values) {
  double id{};
  if (count != 1 || !JS_IsNumber(*values) || JS_ToFloat64(context, &id, *values) != 0 || !std::isfinite(id) || std::trunc(id) != id || id < 1 || id > PreviewGameState::MAX_EVENT_ID) {
    return JS_UNDEFINED;
  }

  const Value events(context, JS_GetPropertyStr(context, receiver, "_events"));
  if (JS_IsException(events.get())) {
    return JS_EXCEPTION;
  }

  return JS_GetPropertyUint32(context, events.get(), static_cast<std::uint32_t>(id));
}

bool installEvents(JSContext* context, const Value& map, const PreviewGameState& game) {
  const Value events(context, JS_NewArray(context));
  if (JS_IsException(events.get())) {
    return false;
  }

  // Both lookup forms refer to the same disposable objects for this run.
  if (game.eventMap == member(game.summary, "mapId")) {
    for (const auto& item : game.events) {
      const Value event(context);
      if (!event.put("_x", JS_NewFloat64(context, item.x)) || !event.put("_y", JS_NewFloat64(context, item.y)) || JS_SetPropertyUint32(context, events.get(), item.id, event.copy()) <= 0) {
        return false;
      }
    }
  }

  return map.put("_events", events.copy()) && map.put("event", JS_NewCFunction(context, eventById, "event", 1));
}

bool installDebugger(JSContext* context, const Value& global, ScriptPreview::Version version, int width, int height) {
  const Value debug(context);
  auto& state = session(context);
  if (!debug.put("inspect", JS_NewCFunction(context, watch, "inspect", 2)) || !debug.put("breakpoint", JS_NewCFunction(context, breakpoint, "breakpoint", 0)) ||
      !debug.put("attached", JS_NewBool(context, state.game != nullptr)) || !global.put("debug", debug.copy())) {
    return false;
  }

  inspect(state, "Stage", "Width", std::to_string(width));
  inspect(state, "Stage", "Height", std::to_string(height));
  inspect(state, "Preview", "Engine", version == ScriptPreview::Version::MV ? "MV" : "MZ");
  if (!state.game) {
    return true;
  }

  for (int index = 0; index < 2; ++index) {
    const Value table(context);
    if (!table.put("value", JS_NewCFunctionMagic(context, gameValue, "value", 1, JS_CFUNC_generic_magic, index)) || !global.put(index == 0 ? "$gameSwitches" : "$gameVariables", table.copy())) {
      return false;
    }
  }

  for (std::size_t index = 0; index < GAME_METHODS.size(); ++index) {
    const auto& method = GAME_METHODS.at(index);
    const Value object(context);
    if (std::string_view(method.owner) == "$gameMap" && !installEvents(context, object, *state.game)) {
      return false;
    }

    if (std::string_view(method.owner) == "$gamePlayer") {
      for (const auto* key : {"x", "y"}) {
        const double position = metric(member(state.game->summary, "player"), key);
        if (!object.put(key, JS_NewFloat64(context, position))) {
          return false;
        }

        inspect(state, "Player", key, Json(position).dump());
      }
    }

    inspect(state, "Game", method.key, Json(gameMetric(*state.game, method)).dump());
    if (!object.put(method.name, JS_NewCFunctionMagic(context, readMetric, method.name, 0, JS_CFUNC_generic_magic, static_cast<int>(index))) || !global.put(method.owner, object.copy())) {
      return false;
    }
  }

  return true;
}

void locate(JSContext* context, JSValueConst error) {
  auto& state = session(context);
  if (!state.debugging || !JS_IsFunction(context, state.readStack.get())) {
    return;
  }

  const Value trace(context, JS_Call(context, state.readStack.get(), error, 0, nullptr));
  if (!JS_IsString(trace.get())) {
    return;
  }

  std::size_t size{};
  const char* bytes = JS_ToCStringLen(context, &size, trace.get());
  if (bytes == nullptr) {
    return;
  }

  constexpr std::string_view filename = "preview.js:";
  const std::string_view stack(bytes, size);
  if (const auto found = stack.find(filename); found != std::string_view::npos) {
    const auto position = stack.substr(found + filename.size());
    int line{};
    const auto [end, errorCode] = std::from_chars(position.data(), position.data() + position.size(), line);
    if (errorCode == std::errc{} && line > 0) {
      state.result.line = line;
      state.result.column = 1;
      if (end < position.data() + position.size() && *end == ':') {
        int column{};
        if (std::from_chars(end + 1, position.data() + position.size(), column).ec == std::errc{} && column > 0) {
          state.result.column = column;
        }
      }
    }
  }

  JS_FreeCString(context, bytes);
}

// Never invoke user getters or toString methods while reporting a failure.
std::string exceptionMessage(JSContext* context) {
  const Value exception(context, JS_GetException(context));
  std::string message;
  if (JS_IsString(exception.get())) {
    append(context, exception.get(), message);
  } else if (JS_IsError(exception.get())) {
    locate(context, exception.get());
    const auto atom = JS_NewAtom(context, "message");
    if (atom == JS_ATOM_NULL) {
      return "JavaScript preview failed";
    }

    JSPropertyDescriptor property{};
    if (JS_GetOwnProperty(context, &property, exception.get(), atom) == 1) {
      if (JS_IsString(property.value)) {
        append(context, property.value, message);
      }

      JS_FreeValue(context, property.value);
      JS_FreeValue(context, property.getter);
      JS_FreeValue(context, property.setter);
    }

    JS_FreeAtom(context, atom);
  }

  return message.empty() ? "JavaScript preview failed" : message;
}

bool install(JSContext* context, ScriptPreview::Version version, int width, int height) {
  auto& state = session(context);
  const Value global(context, JS_GetGlobalObject(context));
  if (state.debugging && !installDebugger(context, global, version, width, height)) {
    return false;
  }

  const Value prototype(context);
  const Value constructor(context, JS_NewCFunction2(context, graphics, "Graphics", 0, JS_CFUNC_constructor_or_func, 0));
  if (JS_IsException(prototype.get()) || JS_IsException(constructor.get()) || JS_IsException(state.graphics.get()) || JS_SetPrototype(context, state.graphics.get(), prototype.get()) < 0 ||
      JS_SetConstructor(context, constructor.get(), prototype.get()) < 0) {
    return false;
  }

  for (std::size_t index = 0; index < METHODS.size(); ++index) {
    const auto& method = METHODS.at(index);
    if (!prototype.put(method.name, JS_NewCFunctionMagic(context, record, method.name, method.maximum, JS_CFUNC_generic_magic, static_cast<int>(index)))) {
      return false;
    }
  }

  const Value console(context);
  for (const auto* name : {"log", "warn", "error"}) {
    if (!console.put(name, JS_NewCFunction(context, logMessage, name, 1))) {
      return false;
    }
  }

  for (const auto* name : {"show", "hide", "focus", "blur", "close", "minimize", "maximize", "restore", "on"}) {
    if (!state.window.put(name, JS_NewCFunction(context, window, name, 0))) {
      return false;
    }
  }

  const Value screen(context);
  for (const auto* item : std::array<const Value*, 2>{&screen, &state.window}) {
    if (!item->put("width", JS_NewInt32(context, width)) || !item->put("height", JS_NewInt32(context, height))) {
      return false;
    }
  }

  const Value pixi(context);
  JSClassDef textClass{};
  textClass.class_name = "PreviewText";
  auto* runtime = JS_GetRuntime(context);
  JS_NewClassID(runtime, &state.textClass);
  const Value textPrototype(context);
  const Value textConstructor(context, JS_NewCFunction2(context, createText, "Text", 2, JS_CFUNC_constructor, 0));
  if (JS_NewClass(runtime, state.textClass, &textClass) < 0 || JS_IsException(textPrototype.get()) || JS_IsException(textConstructor.get()) ||
      JS_SetConstructor(context, textConstructor.get(), textPrototype.get()) < 0 || !pixi.put("Text", textConstructor.copy())) {
    return false;
  }

  JS_SetClassProto(context, state.textClass, textPrototype.copy());

  const Value utils(context);
  const Value manager(context);
  const Value scene(context);
  const Value windowType(context);
  const Value math(context, JS_GetPropertyStr(context, global.get(), "Math"));
  const bool mv = version == ScriptPreview::Version::MV;
  return math.put("random", JS_NewCFunction(context, randomValue, "random", 0)) && screen.put("boxWidth", JS_NewInt32(context, width)) && screen.put("boxHeight", JS_NewInt32(context, height)) &&
         utils.put("RPGMAKER_NAME", JS_NewString(context, mv ? "MV" : "MZ")) && pixi.put("VERSION", JS_NewString(context, mv ? "4.5.4" : "5.3.12")) && pixi.put("Graphics", constructor.copy()) &&
         scene.put("addChild", JS_NewCFunction(context, addChild, "addChild", 1)) && manager.put("_scene", scene.copy()) && windowType.put("get", JS_NewCFunction(context, window, "get", 0)) &&
         state.nw.put("Window", windowType.copy()) && global.put("nw", state.nw.copy()) && global.put("require", JS_NewCFunction(context, requireStub, "require", 1)) &&
         global.put("console", console.copy()) && global.put("SceneManager", manager.copy()) && global.put("Graphics", screen.copy()) && global.put("Utils", utils.copy()) &&
         global.put("PIXI", pixi.copy()) && global.put("graphics", state.graphics.copy());
}

} // namespace

ScriptPreview::Result ScriptPreview::run(std::string_view script, Version version, int width, int height) {
  return evaluate(script, version, width, height, false);
}

ScriptPreview::Result ScriptPreview::debug(std::string_view script, Version version, int width, int height) {
  return evaluate(script, version, width, height, true);
}

void ScriptPreview::observe(std::weak_ptr<const PreviewGameState> game) {
  observedGame() = std::move(game);
}

ScriptPreview::Result ScriptPreview::evaluate(std::string_view script, Version version, int width, int height, bool debugging) {
  if (script.size() > MAX_SOURCE_BYTES || script.contains('\0')) {
    return {.error = "Preview script is too long or contains a null byte"};
  }

  if (width <= 0 || height <= 0 || width > MAX_DIMENSION || height > MAX_DIMENSION) {
    return {.error = "Invalid preview dimensions"};
  }

  const std::unique_ptr<JSRuntime, decltype(&JS_FreeRuntime)> runtime(JS_NewRuntime(), JS_FreeRuntime);
  if (!runtime) {
    return {.error = "Cannot create JavaScript runtime"};
  }

  JS_SetMemoryLimit(runtime.get(), HEAP_LIMIT);
  JS_SetMaxStackSize(runtime.get(), STACK_LIMIT);
  JS_SetCanBlock(runtime.get(), false);

  // No libc helpers, module loader, timers, event loop, process or project bindings.
  const std::unique_ptr<JSContext, decltype(&JS_FreeContext)> context(JS_NewContextRaw(runtime.get()), JS_FreeContext);
  auto* engine = context.get();
  if (engine == nullptr || JS_AddIntrinsicBaseObjects(engine) != 0 || JS_AddIntrinsicEval(engine) != 0 || JS_AddIntrinsicJSON(engine) != 0 || JS_AddIntrinsicPromise(engine) != 0) {
    return {.error = "Cannot initialize JavaScript context"};
  }

  Session state(engine);
  state.debugging = debugging;
  if (debugging) {
    state.game = observedGame().lock();
  }

  JS_SetContextOpaque(engine, &state);
  if (!install(engine, version, width, height)) {
    return {.error = "Cannot initialize preview bindings"};
  }

  const std::string source(script);
  state.deadline = Clock::now() + TIME_LIMIT;
  JS_SetInterruptHandler(runtime.get(), interrupt, &state);
  const Value evaluated(engine, JS_Eval(engine, source.c_str(), source.size(), "preview.js", JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_STRICT));
  if (state.interrupted || Clock::now() >= state.deadline) {
    state.result.error = "JavaScript preview execution limit exceeded";
  } else if (JS_IsException(evaluated.get())) {
    const auto message = exceptionMessage(engine);
    if (!state.result.stopped) {
      state.result.error = message;
    }
  } else if (JS_IsPromise(evaluated.get()) || JS_IsJobPending(runtime.get())) {
    state.result.error = "Asynchronous scripts are unavailable in previews";
  }

  JS_SetInterruptHandler(runtime.get(), nullptr, nullptr);
  JS_SetContextOpaque(engine, nullptr);
  if (!state.result.error.empty()) {
    state.result.commands.clear();
  }

  return std::move(state.result);
}

} // namespace editor
