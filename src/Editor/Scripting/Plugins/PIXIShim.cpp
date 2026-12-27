#include "Editor/Scripting/Plugins/PIXIShim.hpp"

#include "glacier/core/Translation.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Effect = glacier::render::ImageEffect;
using Json = nlohmann::ordered_json;
using Version = PIXIShim::Version;
using glacier::tr;
using glacier::trFormat;

constexpr std::size_t MAX_UNIFORMS = 32;
constexpr std::string_view PARAMETER_IDS = "ABCDEFGHIJKLMNOP";
constexpr std::string_view DIGITS = "0123456789";
constexpr std::string_view LETTERS = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_";
constexpr std::string_view SPACE = " \r\n\t";
constexpr std::array TYPES{"float", "int", "bool", "vec2", "vec3", "vec4"};
constexpr std::array RESERVED{
    "texture2D", "sampler2D", "main", "true",   "false",   "precision", "const", "uniform", "varying", "layout", "void",  "if",        "else",
    "while",     "for",       "do",   "return", "discard", "continue",  "break", "struct",  "in",      "out",    "inout", "attribute",
};
constexpr std::array GLOBALS{"inputSize", "inputPixel", "inputClamp", "outputFrame", "filterArea", "filterClamp", "resolution"};
constexpr std::array FUNCTIONS{
    "float",     "vec2",    "vec3",  "vec4",  "abs",  "min",   "max", "clamp", "mix", "step", "smoothstep", "dot", "length",  "distance",
    "normalize", "reflect", "fract", "floor", "ceil", "round", "mod", "pow",   "exp", "sqrt", "sin",        "cos", "radians", "degrees",
};

bool named(const auto& names, std::string_view token) {
  return std::ranges::any_of(names, [token](std::string_view name) {
    return name == token;
  });
}

bool precision(std::string_view token) {
  return token == "lowp" || token == "mediump" || token == "highp";
}

std::string number(float value) {
  auto text = std::format("{}", value);
  if (text.find_first_of(".eE") == std::string::npos) {
    text += ".0";
  }

  return text;
}

int components(std::string_view type) {
  if (type == "vec4") {
    return 4;
  }

  if (type == "vec3") {
    return 3;
  }

  return type == "vec2" ? 2 : 1;
}

struct Expression {
  std::string_view type;
  std::string code;
  bool compound{};

  // Substituted expressions occupy a primary-expression slot. An atom such
  // as a constructor or swizzle can be reused without further parentheses.
  void asPrimary() {
    if (compound) {
      code = '(' + code + ')';
      compound = false;
    }
  }
};

struct Helper {
  std::vector<std::string_view> types;
  Expression body;
};

struct Variable {
  Expression value;
  bool writable{};
};

// Tokenize only the declaration and expression grammar below. Shader text
// outside that grammar never enters the generated fragment, even in comments.
bool tokenize(std::string_view text, std::vector<std::string_view>& tokens) {
  if (text.empty() || text.size() > Effect::MAX_SOURCE_BYTES || text.contains('\0') || text.contains('\\')) {
    return false;
  }

  bool guarded = false;
  while (!text.empty()) {
    if (SPACE.contains(text.front())) {
      text.remove_prefix(1);
      continue;
    }

    if (text.starts_with("//") || text.starts_with('#')) {
      const auto end = text.find_first_of("\r\n");
      const auto line = text.substr(0, end);
      if (line.starts_with('#')) {
        const auto directive = line.substr(0, line.find_last_not_of(SPACE) + 1);
        if (directive == "#ifdef GL_ES" && !guarded) {
          guarded = true;
        } else if (directive == "#endif" && guarded) {
          guarded = false;
        } else if (directive != "#version 100" || !tokens.empty()) {
          return false;
        }
      }

      text.remove_prefix(line.size());
      continue;
    }

    if (text.starts_with("/*")) {
      const auto end = text.find("*/", 2);
      if (end == std::string_view::npos) {
        return false;
      }

      text.remove_prefix(end + 2);
      continue;
    }

    std::size_t length = 1;
    if (LETTERS.contains(text.front())) {
      while (length < text.size() && (LETTERS.contains(text.at(length)) || DIGITS.contains(text.at(length)))) {
        ++length;
      }
    } else if (DIGITS.contains(text.front()) || (text.starts_with('.') && text.size() > 1 && DIGITS.contains(text.at(1)))) {
      float value{};
      const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
      if (result.ec != std::errc{} || !std::isfinite(value)) {
        return false;
      }

      length = static_cast<std::size_t>(result.ptr - text.data());
    } else if (text.starts_with("+=") || text.starts_with("-=") || text.starts_with("*=") || text.starts_with("/=")) {
      length = 2;
    } else if (!std::string_view("{}().,;=+-*/<>?:!").contains(text.front()) || text.starts_with("++") || text.starts_with("--")) {
      return false;
    }

    if (length > 64 || tokens.size() >= Effect::MAX_TOKENS) {
      return false;
    }

    tokens.push_back(text.substr(0, length));
    text.remove_prefix(length);
  }

  return !guarded;
}

Json initialValue(std::string_view type) {
  if (type == "bool") {
    return false;
  }

  if (type == "int") {
    return 0;
  }

  if (type == "float") {
    return 0.0;
  }

  auto value = Json::array();
  for (int index = 0; index < components(type); ++index) {
    value.push_back(0.0);
  }

  return value;
}

std::string uniformValue(std::string_view type, const Json& value) {
  if (type == "bool") {
    if (!value.is_boolean()) {
      return {};
    }

    return value.get<bool>() ? "(1>0)" : "(0>1)";
  }

  if (type == "int") {
    if (!value.is_number_integer() || value.get<double>() < std::numeric_limits<int>::min() || value.get<double>() > std::numeric_limits<int>::max()) {
      return {};
    }

    return std::to_string(value.get<int>());
  }

  const auto scalar = [](const Json& item) -> std::string {
    if (!item.is_number()) {
      return {};
    }

    const auto scalarValue = item.get<double>();
    if (!std::isfinite(scalarValue) || std::abs(scalarValue) > std::numeric_limits<float>::max()) {
      return {};
    }

    return number(static_cast<float>(scalarValue));
  };

  if (type == "float") {
    return scalar(value);
  }

  if (!value.is_array() || value.size() != static_cast<std::size_t>(components(type))) {
    return {};
  }

  std::string result(type);
  result += '(';
  for (const auto& item : value) {
    const auto part = scalar(item);
    if (part.empty()) {
      return {};
    }

    if (result.back() != '(') {
      result += ',';
    }

    result += part;
  }

  return result + ')';
}

Expression builtin(Version version, std::string_view name, int width, int height) {
  const auto pixelsWide = static_cast<float>(width);
  const auto pixelsHigh = static_cast<float>(height);
  const auto vector = [](float first, float second, float third, float fourth) -> Expression {
    return {.type = "vec4", .code = std::format("vec4({},{},{},{})", number(first), number(second), number(third), number(fourth))};
  };

  if (name == "filterArea") {
    return vector(pixelsWide, pixelsHigh, 0, 0);
  }

  if (version == Version::MV) {
    if (name == "filterClamp") {
      return vector(0, 0, (pixelsWide - 1) / pixelsWide, (pixelsHigh - 1) / pixelsHigh);
    }

    return {};
  }

  if (name == "resolution") {
    return {.type = "float", .code = "1.0"};
  }

  if (name == "outputFrame") {
    return vector(0, 0, pixelsWide, pixelsHigh);
  }

  if (name == "inputSize" || name == "inputPixel") {
    return vector(pixelsWide, pixelsHigh, 1 / pixelsWide, 1 / pixelsHigh);
  }

  if (name == "inputClamp" || name == "filterClamp") {
    return vector(0.5F / pixelsWide, 0.5F / pixelsHigh, 1 - (0.5F / pixelsWide), 1 - (0.5F / pixelsHigh));
  }

  return {};
}

// Inline a bounded sequence of local assignments into one expression. The
// host owns all resource bindings and glslang checks the resulting types.
class Filter {
public:
  Filter(Version version, int width, int height, const Json& uniforms, std::string& error)
  : m_version(version)
  , m_width(width)
  , m_height(height)
  , m_uniforms(uniforms)
  , m_error(error) {}

  ~Filter() = default;
  Filter(Filter&&) = delete;
  Filter& operator=(Filter&&) = delete;
  Filter(const Filter&) = delete;
  Filter& operator=(const Filter&) = delete;

  bool declarations(std::string_view fragment, Json* defaults = nullptr) {
    if (!tokenize(fragment, m_tokens)) {
      m_error = tr("Unsupported PIXI filter token, directive or source length.");
      return false;
    }

    while (!peek().empty() && !take("void")) {
      if (!declaration(defaults)) {
        return false;
      }
    }

    return true;
  }

  std::string translate(std::string_view fragment) {
    if (!declarations(fragment)) {
      return {};
    }

    if (m_bound != m_uniforms.size()) {
      m_error = tr("Supply values only for the declared custom PIXI uniforms.");
      return {};
    }

    if (!take("main") || !take("(")) {
      return {};
    }

    take("void");
    if (!take(")") || !take("{")) {
      return {};
    }

    const auto result = m_variables.emplace("gl_FragColor", Variable{.value = {.type = "vec4", .code = {}}, .writable = true}).first;
    while (!take("}")) {
      if (!statement()) {
        return {};
      }
    }

    const auto& output = result->second.value.code;
    if (output.empty() || output.contains('@') || !peek().empty()) {
      m_error = tr("The PIXI filter must have one main function that writes gl_FragColor.");
      return {};
    }

    return std::format("vec4 effect(vec4 color, vec2 uv) {{ return unpremultiply({}); }}", output);
  }

private:
  [[nodiscard]] std::string_view peek() const {
    return m_position == m_tokens.size() ? std::string_view{} : m_tokens.at(m_position);
  }

  std::string_view next() {
    const auto token = peek();
    if (!token.empty()) {
      ++m_position;
    }

    return token;
  }

  bool take(std::string_view token) {
    if (peek() != token) {
      return false;
    }

    ++m_position;
    return true;
  }

  [[nodiscard]] bool fresh(std::string_view name) const {
    return !name.empty() && LETTERS.contains(name.front()) && !name.starts_with("gl_") && !name.contains("__") && !m_variables.contains(name) && !named(TYPES, name) && !named(FUNCTIONS, name) &&
           !named(RESERVED, name) && !precision(name);
  }

  bool declaration(Json* defaults) {
    if (take("precision")) {
      return precision(next()) && (take("float") || take("int")) && take(";");
    }

    if (peek() == "const") {
      return statement();
    }

    if (named(TYPES, peek())) {
      return helper();
    }

    const bool varying = take("varying");
    if (!varying && !take("uniform")) {
      m_error = tr("Expected a PIXI uniform, varying, constant, value helper or main function.");
      return false;
    }

    if (precision(peek())) {
      next();
    }

    const auto type = next();
    const auto name = next();
    if (!fresh(name) || !take(";")) {
      return false;
    }

    Expression value;
    if (varying) {
      if (type != "vec2" || name != "vTextureCoord") {
        m_error = tr("The only supported PIXI varying is vec2 vTextureCoord.");
        return false;
      }

      value = {.type = type, .code = "uv"};
    } else if (name == "uSampler" || type == "sampler2D") {
      if (type != "sampler2D" || name != "uSampler") {
        m_error = tr("PIXI previews accept one sampler2D named uSampler.");
        return false;
      }

      value = {.type = type, .code = {}};
    } else if (named(GLOBALS, name)) {
      value = builtin(m_version, name, m_width, m_height);
      if (value.type != type) {
        m_error = trFormat("PIXI uniform '{}' is unavailable or has the wrong type for this engine.", name);
        return false;
      }
    } else {
      if (name == "vTextureCoord" || !named(TYPES, type)) {
        m_error = trFormat("Unsupported PIXI uniform '{}'.", name);
        return false;
      }

      if (++m_bound > MAX_UNIFORMS) {
        m_error = trFormat("PIXI previews allow at most {} custom uniforms.", MAX_UNIFORMS);
        return false;
      }

      if (defaults != nullptr) {
        defaults->emplace(std::string(name), initialValue(type));
      }

      const auto item = m_uniforms.find(std::string(name));
      if (item != m_uniforms.end()) {
        value = {.type = type, .code = uniformValue(type, *item)};
        value.compound = value.code.starts_with('-');
      }

      if (value.code.empty()) {
        m_error = trFormat("Supply a finite {} value for PIXI uniform '{}'.", type, name);
        return false;
      }
    }

    m_variables.emplace(name, Variable{.value = std::move(value), .writable = false});
    return true;
  }

  // Bound the total expansion work as well as the final expression checked
  // by ImageEffect. This includes unused locals and discarded helper results.
  bool record(std::size_t bytes) {
    m_expanded += bytes;
    if (bytes > Effect::MAX_SOURCE_BYTES || m_expanded > 8 * Effect::MAX_SOURCE_BYTES) {
      m_error = tr("The expanded PIXI filter exceeds the shader size limit.");
      return false;
    }

    return true;
  }

  // Parse a helper exactly once. Only previous definitions are visible, so
  // calls cannot be recursive. A parameter is a private two-byte marker that
  // cannot be lexed from the input. Markers never enter the submitted shader.
  bool helper() {
    const auto type = next();
    const auto name = next();
    if (!fresh(name) || named(GLOBALS, name) || name == "uSampler" || name == "vTextureCoord" || m_helpers.contains(name) || !take("(")) {
      return false;
    }

    m_inHelper = true;
    Helper function;
    if (peek() != ")" && !take("void")) {
      while (true) {
        const bool constant = take("const");
        take("in");
        if (precision(peek())) {
          next();
        }

        const auto input = next();
        const auto parameter = next();
        if (!named(TYPES, input) || !fresh(parameter) || parameter == "uSampler" || parameter == "vTextureCoord" || named(GLOBALS, parameter) || function.types.size() >= PARAMETER_IDS.size()) {
          m_error = tr("PIXI helpers require a short list of named scalar or vector inputs.");
          return false;
        }

        std::string marker = "@";
        marker += PARAMETER_IDS.at(function.types.size());
        function.types.push_back(input);
        m_locals.push_back(parameter);
        m_variables.emplace(parameter, Variable{.value = {.type = input, .code = std::move(marker)}, .writable = !constant});
        if (!take(",")) {
          break;
        }
      }
    }

    if (!take(")") || !take("{")) {
      return false;
    }

    while (!take("return")) {
      if (!statement()) {
        return false;
      }
    }

    function.body = expression();
    if (function.body.code.empty() || function.body.type != type || !take(";") || !take("}") || !record(function.body.code.size())) {
      if (m_error.empty()) {
        m_error = trFormat("PIXI helper '{}' must end with one {} return value.", name, type);
      }

      return false;
    }

    for (const auto local : m_locals) {
      m_variables.erase(local);
    }

    m_locals.clear();
    m_inHelper = false;
    m_helpers.emplace(name, std::move(function));
    return true;
  }

  // NOLINTNEXTLINE(misc-no-recursion) Each nested expression checks MAX_DEPTH.
  Expression substitute(const Helper& function, std::size_t depth) {
    std::vector<std::string> arguments;
    for (const auto type : function.types) {
      if (!arguments.empty() && !take(",")) {
        return {};
      }

      auto value = expression(depth + 1);
      if (value.code.empty() || value.type != type) {
        m_error = trFormat("Expected a {} argument in the PIXI helper call.", type);
        return {};
      }

      value.asPrimary();
      if (!record(value.code.size())) {
        return {};
      }

      arguments.push_back(std::move(value.code));
    }

    if (!take(")")) {
      return {};
    }

    // Inspect only the template, never the inserted arguments. An argument
    // may refer to a parameter of its enclosing helper.
    std::string_view rest(function.body.code);
    Expression result{.type = function.body.type, .code = {}, .compound = function.body.compound};
    while (!rest.empty()) {
      const auto marker = rest.find('@');
      if (marker == std::string_view::npos) {
        result.code += rest;
        break;
      }

      if (marker + 1 >= rest.size()) {
        return {};
      }

      const auto index = PARAMETER_IDS.find(rest.at(marker + 1));
      if (index >= arguments.size() || result.code.size() + marker + arguments.at(index).size() > Effect::MAX_SOURCE_BYTES) {
        m_error = tr("The expanded PIXI helper exceeds the shader size limit.");
        return {};
      }

      result.code += rest.substr(0, marker);
      result.code += arguments.at(index);
      rest.remove_prefix(marker + 2);
    }

    if (!record(result.code.size())) {
      return {};
    }

    result.asPrimary();
    return result;
  }

  static int precedence(std::string_view op) {
    if (op == "*" || op == "/") {
      return 3;
    }

    if (op == "+" || op == "-") {
      return 2;
    }

    return op == "<" || op == ">" ? 1 : 0;
  }

  // NOLINTNEXTLINE(misc-no-recursion) Each nested expression checks MAX_DEPTH.
  Expression expression(std::size_t depth = 0, int minimum = 0) {
    if (depth > Effect::MAX_DEPTH) {
      m_error = tr("The PIXI expression is nested too deeply.");
      return {};
    }

    auto result = primary(depth);
    while (!result.code.empty() && precedence(peek()) > minimum) {
      const auto op = next();
      const auto right = expression(depth + 1, precedence(op));
      if (right.code.empty() || result.code.size() + right.code.size() > Effect::MAX_SOURCE_BYTES) {
        return {};
      }

      if (precedence(op) == 1) {
        result.type = "bool";
      } else if (components(right.type) > components(result.type) || (right.type == "float" && result.type == "int")) {
        result.type = right.type;
      }

      result.code += std::format(" {} {}", op, right.code);
      result.compound = true;
    }

    if (minimum == 0 && !result.code.empty() && take("?")) {
      const auto yes = expression(depth + 1);
      if (result.type != "bool" || yes.code.empty() || !take(":")) {
        return {};
      }

      const auto no = expression(depth + 1);
      if (yes.type != no.type || no.code.empty() || result.code.size() + yes.code.size() + no.code.size() > Effect::MAX_SOURCE_BYTES) {
        return {};
      }

      result = {.type = yes.type, .code = std::format("{}?{}:{}", result.code, yes.code, no.code), .compound = true};
    }

    return result;
  }

  // NOLINTNEXTLINE(misc-no-recursion) Each nested expression checks MAX_DEPTH.
  Expression call(std::string_view name, std::size_t depth) {
    if (const auto found = m_helpers.find(name); found != m_helpers.end()) {
      return substitute(found->second, depth);
    }

    if (name == "texture2D") {
      if (++m_samples > Effect::MAX_SAMPLES) {
        m_error = tr("The PIXI filter exceeds the texture sample limit.");
        return {};
      }

      if (!m_variables.contains("uSampler") || !take("uSampler") || !take(",")) {
        m_error = tr("Sample only the declared uSampler texture.");
        return {};
      }

      const auto pos = expression(depth + 1);
      if (pos.type != "vec2" || !take(")")) {
        return {};
      }

      return {.type = "vec4", .code = std::format("samplePremultiplied({})", pos.code)};
    }

    if (!named(FUNCTIONS, name)) {
      m_error = trFormat("Unsupported PIXI filter function '{}'.", name);
      return {};
    }

    std::string code(name);
    code += '(';
    std::string_view type;
    while (true) {
      const auto argument = expression(depth + 1);
      if (argument.code.empty() || code.size() + argument.code.size() > Effect::MAX_SOURCE_BYTES) {
        return {};
      }

      if (!type.empty()) {
        code += ',';
      }

      if (type.empty() || components(argument.type) > components(type)) {
        type = argument.type;
      }

      code += argument.code;
      if (!take(",")) {
        break;
      }
    }

    if (!take(")")) {
      return {};
    }

    if (named(TYPES, name)) {
      type = name;
    } else if (name == "dot" || name == "length" || name == "distance") {
      type = "float";
    }

    return {.type = type, .code = code + ')'};
  }

  // NOLINTNEXTLINE(misc-no-recursion) Each nested expression checks MAX_DEPTH.
  Expression primary(std::size_t depth) {
    const auto token = next();
    if (token.empty()) {
      return {};
    }

    Expression value;
    if (token == "(") {
      value = expression(depth + 1);
      if (value.code.empty() || !take(")")) {
        return {};
      }

      value.code = '(' + value.code + ')';
      value.compound = false;
    } else if (token == "-" || token == "+" || token == "!") {
      value = expression(depth + 1, 3);
      if (value.code.empty()) {
        return {};
      }

      value.code = std::format("{}({})", token, value.code);
      value.compound = true;
    } else if (token == "gl_FragCoord") {
      if (peek() != ".") {
        m_error = tr("Only image-relative gl_FragCoord.x and gl_FragCoord.y are available.");
        return {};
      }

      // Resolve pixel coordinates inside the filter texture, independently
      // of the preview widget's position, scaling and graphics backend.
      value = {.type = "vec2", .code = std::format("(uv * vec2({}.0,{}.0))", m_width, m_height)};
    } else if (token == "true" || token == "false") {
      value = {.type = "bool", .code = token == "true" ? "(1>0)" : "(0>1)"};
    } else if (DIGITS.contains(token.front()) || (token.starts_with('.') && token.size() > 1)) {
      value = {.type = token.find_first_of(".eE") == std::string_view::npos ? "int" : "float", .code = std::string(token)};
    } else if (take("(")) {
      value = call(token, depth);
    } else {
      const auto found = m_variables.find(token);
      if (found == m_variables.end() || found->second.value.code.empty()) {
        m_error = trFormat("Missing or unsupported PIXI filter input '{}'.", token);
        return {};
      }

      value = found->second.value;
      value.asPrimary();
    }

    if (!value.code.empty() && take(".")) {
      const auto fields = next();
      const auto count = static_cast<std::size_t>(components(value.type));
      const auto coords = std::string_view("xyzw").substr(0, count);
      const auto colors = std::string_view("rgba").substr(0, count);
      if (count < 2 || fields.empty() || fields.size() > 4 || (fields.find_first_not_of(coords) != std::string_view::npos && fields.find_first_not_of(colors) != std::string_view::npos)) {
        m_error = trFormat("Invalid field '{}' for a PIXI {}.", fields, value.type);
        return {};
      }

      constexpr std::array<std::string_view, 4> types{"float", "vec2", "vec3", "vec4"};
      value.code += '.';
      value.code += fields;
      value.type = types.at(fields.size() - 1);
    }

    return value;
  }

  bool statement() {
    const bool constant = take("const");
    const bool qualified = precision(peek());
    if (qualified) {
      next();
    }

    const bool declared = named(TYPES, peek());
    const auto type = declared ? next() : std::string_view{};
    const auto name = next();
    const auto found = m_variables.find(name);
    if (declared) {
      if (!fresh(name) || named(GLOBALS, name) || name == "uSampler" || name == "vTextureCoord") {
        return false;
      }
    } else if (qualified || constant || found == m_variables.end() || !found->second.writable) {
      m_error = tr("Only local assignments and gl_FragColor writes are supported in PIXI filters.");
      return false;
    }

    const Expression initial{.type = type, .code = {}};
    const auto& previous = declared ? initial : found->second.value;
    auto target = previous.type;
    std::string_view fields;
    if (take(".")) {
      if (target != "vec4" || previous.code.empty()) {
        return false;
      }

      fields = next();
      if (fields == "rgb" || fields == "xyz") {
        target = "vec3";
      } else if (fields == "a" || fields == "w") {
        target = "float";
      } else {
        return false;
      }
    }

    const auto op = next();
    const bool compound = op != "=";
    if (compound && (previous.code.empty() || (op != "+=" && op != "-=" && op != "*=" && op != "/="))) {
      return false;
    }

    auto value = expression();
    if (value.code.empty() || !take(";")) {
      return false;
    }

    const bool scalarOperand = compound && value.type == "float" && components(target) > 1;
    if (value.type != target && !scalarOperand) {
      m_error = trFormat("Expected a {} expression for '{}'.", target, name);
      return false;
    }

    if (compound) {
      const auto suffix = fields.empty() ? std::string{} : std::format(".{}", fields);
      value.code = std::format("({}){} {} ({})", previous.code, suffix, op.front(), value.code);
      value.compound = true;
    }

    if (fields.size() == 3) {
      value.code = std::format("vec4({},({}).a)", value.code, previous.code);
    } else if (!fields.empty()) {
      value.code = std::format("vec4(({}).rgb,{})", previous.code, value.code);
    }

    if (!fields.empty()) {
      value.compound = false;
    }

    if (!record(value.code.size())) {
      return false;
    }

    if (declared && m_inHelper) {
      m_locals.push_back(name);
    }

    value.type = previous.type;
    m_variables.insert_or_assign(name, Variable{.value = std::move(value), .writable = !constant});
    return true;
  }

  Version m_version;
  int m_width;
  int m_height;
  const Json& m_uniforms;
  std::string& m_error;
  std::vector<std::string_view> m_tokens;
  std::size_t m_position{};
  std::size_t m_bound{};
  std::size_t m_samples{};
  std::size_t m_expanded{};
  bool m_inHelper{};
  std::vector<std::string_view> m_locals;
  std::map<std::string_view, Helper> m_helpers;
  std::map<std::string_view, Variable> m_variables;
};
} // namespace

Json PIXIShim::defaults(std::string_view fragment) {
  Json values = Json::object();
  std::string error;
  // MZ includes the legacy MV uniforms. Inspect the declaration prefix even
  // while the user is editing the body of main.
  Filter filter(Version::MZ, 1, 1, values, error);
  if (!filter.declarations(fragment, &values)) {
    return Json::object();
  }

  return values;
}

std::shared_ptr<const glacier::render::ImageEffect> PIXIShim::compile(glacier::render::BackendType backend, Version version, std::string_view fragment, int width, int height,
                                                                      const nlohmann::ordered_json& uniforms, std::string& error) {
  error.clear();
  if (version != Version::MV && version != Version::MZ) {
    error = tr("Select the MV or MZ PIXI filter version.");
    return {};
  }

  if (width <= 0 || height <= 0 || width > 16384 || height > 16384) {
    error = tr("PIXI preview dimensions must be between 1 and 16384 pixels.");
    return {};
  }

  if (!uniforms.is_object()) {
    error = tr("Supply PIXI uniforms as a JSON object.");
    return {};
  }

  Filter filter(version, width, height, uniforms, error);
  const auto translated = filter.translate(fragment);
  if (translated.empty()) {
    if (error.empty()) {
      error = tr("Expected PIXI uniform declarations and a single main function with simple color expressions.");
    }

    return {};
  }

  return Effect::compile(backend, translated, error);
}
} // namespace editor
