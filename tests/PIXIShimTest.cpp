#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <cstddef>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace {
using Json = nlohmann::ordered_json;
using editor::PIXIShim;
using Version = PIXIShim::Version;
using glacier::render::BackendType;

std::string replace(std::string source, std::string_view token, std::string_view value) {
  const auto start = source.find(token);
  if (start == std::string::npos) {
    return {};
  }

  source.replace(start, token.size(), value);
  return source;
}

std::string output(std::string source, std::string_view body) {
  const auto start = source.find("gl_FragColor");
  const auto end = source.rfind('}');
  if (start == std::string::npos || end == std::string::npos || end <= start) {
    return {};
  }

  source.replace(start, end - start, body);
  return source;
}

bool rejected(std::string_view source, const Json& values, Version version = Version::MV, int width = 8, int height = 4) {
  std::string error;
  const auto effect = PIXIShim::compile(BackendType::Vulkan, version, source, width, height, values, error);
  return !effect && !error.empty() && !error.contains("no native shader compiler");
}

int validate(const std::string& source) {
  const Json values{{"strength", 1.0}};
  if (PIXIShim::defaults(source) != Json{{"strength", 0.0}} || !rejected(source, Json::array()) || !rejected(source, Json::object()) || !rejected(source, {{"strength", false}}) ||
      !rejected(source, {{"strength", "1.0"}}) || !rejected(source, {{"strength", std::numeric_limits<double>::infinity()}}) ||
      !rejected(source, {{"strength", std::numeric_limits<double>::quiet_NaN()}}) || !rejected(source, {{"strength", std::numeric_limits<double>::max()}}) ||
      !rejected(source, {{"strength", 1.0}, {"uSampler", 1}})) {
    return 2;
  }

  if (!rejected(source, values, Version::MV, 0, 4) || !rejected(source, values, Version::MZ, 8, -1) || !rejected(source, values, Version::MZ, 16385, 4) ||
      !rejected(std::string(glacier::render::ImageEffect::MAX_SOURCE_BYTES, ' ') + source, values) || !rejected(source + '\0', values)) {
    return 3;
  }

  const auto typed = replace(source, "uniform float strength;", "uniform highp vec4 strength; uniform bool active; uniform int count; uniform vec2 axis; uniform vec3 tint;");
  const Json expected{{"strength", {0.0, 0.0, 0.0, 0.0}}, {"active", false}, {"count", 0}, {"axis", {0.0, 0.0}}, {"tint", {0.0, 0.0, 0.0}}};
  if (PIXIShim::defaults(typed) != expected) {
    return 4;
  }

  auto wrong = expected;
  wrong.at("axis") = {1.0};
  if (!rejected(typed, wrong)) {
    return 5;
  }

  wrong = expected;
  wrong.at("count") = 1.5;
  if (!rejected(typed, wrong)) {
    return 6;
  }

  wrong = expected;
  wrong.at("active") = 1;
  if (!rejected(typed, wrong)) {
    return 7;
  }

  wrong = expected;
  wrong.at("tint") = {1, "2", 3};
  if (!rejected(typed, wrong)) {
    return 8;
  }

  for (const auto* extra : {
           "#include \"other.frag\"\n",
           "#define uSampler target\n",
           "uniform sampler2D other;\n",
           "uniform float strength;\n",
           "uniform vec4 inputSize;\n",
           "uniform float filterArea;\n",
           "uniform vec4 target[2];\n",
           "varying vec2 second;\n",
           "layout(binding=3) buffer data {};\n",
       }) {
    if (!rejected(extra + source, values)) {
      return 9;
    }
  }

  for (const auto* body : {
           "",
           "discard;",
           "gl_FragColor = main();",
           "gl_FragColor = vec3(1.0);",
           "gl_FragColor = texture2D(other, vTextureCoord);",
           "gl_FragColor = sampleAt(vTextureCoord);",
           "gl_FragColor = gl_FragCoord;",
           "gl_FragColor = c.xrga;",
           "gl_FragColor = vTextureCoord.xyzw;",
           "vec4 while = c; gl_FragColor = while;",
           "for (;;) { } gl_FragColor = c;",
           "strength = 1.0; gl_FragColor = c;",
           "gl_FragColor = c; } void extra() {",
           "gl_FragColor = gl_FragColor;",
       }) {
    if (!rejected(output(source, body), values)) {
      return 10;
    }
  }

  std::string repeated;
  for (int step = 0; step < 16; ++step) {
    repeated += "c += c;";
  }

  if (!rejected(output(source, repeated + "gl_FragColor = c;"), values)) {
    return 11;
  }

  for (const auto* declaration : {
           "float cycle(float arg) { return cycle(arg); }",
           "float first(float arg) { return second(arg); } float second(float arg) { return first(arg); }",
           "float repeat(float arg) { while (arg > 0.0) { arg -= 1.0; } return arg; }",
           "float wrong(float arg) { return vec3(arg); }",
           "float modify(out float arg) { arg = 0.0; return arg; }",
           "float leak(float arg) { float tmp = arg; return tmp; } float access() { return tmp; }",
           "float excess(float arg) { return arg; return arg; }",
           "const float illegal = @A;",
       }) {
    if (!rejected(declaration + source, values)) {
      return 18;
    }
  }

  const auto helper = "float scale(float amount) { return 2.0 * amount; }\n" + source;
  for (const auto* body : {"gl_FragColor = c * scale();", "gl_FragColor = c * scale(1.0, 2.0);", "gl_FragColor = c * scale(c);", "gl_FragColor = c * amount;", "gl_FragColor = c * gl_FragCoord.z;"}) {
    if (!rejected(output(helper, body), values)) {
      return 19;
    }
  }

  using Effect = glacier::render::ImageEffect;
  const auto nested = "gl_FragColor = " + std::string(Effect::MAX_DEPTH + 1, '(') + "c" + std::string(Effect::MAX_DEPTH + 1, ')') + ";";
  std::string samples;
  for (std::size_t index = 0; index < Effect::MAX_SAMPLES; ++index) {
    samples += "c = texture2D(uSampler, vTextureCoord);";
  }

  std::string statements;
  for (std::size_t index = 0; index < Effect::MAX_TOKENS / 4; ++index) {
    statements += "c=c;";
  }

  if (!rejected(output(source, nested), values) || !rejected(output(source, samples + "gl_FragColor = c;"), values) || !rejected(output(source, statements + "gl_FragColor = c;"), values)) {
    return 20;
  }

  std::string growth = "float amount = strength;";
  for (int index = 0; index < 17; ++index) {
    growth += "amount = twice(amount);";
  }

  if (!rejected(output("float twice(float arg) { return arg + arg; }\n" + source, growth + "gl_FragColor = c * amount;"), values)) {
    return 21;
  }

  return 0;
}

int compileFilters(const std::string& source) {
  std::string error;
  const Json values{{"strength", 1.0}};
  const auto first = PIXIShim::compile(BackendType::Vulkan, Version::MV, source, 8, 4, values, error);
  if (!first || !error.empty() || !first->binary() || !first->source().contains("return unpremultiply(mix(") || !first->source().contains("samplePremultiplied(uv)")) {
    std::cerr << error << '\n';
    return 12;
  }

  const auto changed = PIXIShim::compile(BackendType::OpenGL, Version::MZ, source, 8, 4, {{"strength", 0.25}}, error);
  if (!changed || !error.empty() || !changed->source().contains("0.25") || changed->source() == first->source()) {
    std::cerr << error << '\n';
    return 13;
  }

  const auto legacy = output("uniform vec4 filterArea; uniform vec4 filterClamp;\n" + source, "gl_FragColor = c * strength * filterClamp.z * filterArea.x;");
  const auto mv = PIXIShim::compile(BackendType::Vulkan, Version::MV, legacy, 8, 4, values, error);
  if (!mv || !mv->source().contains("vec4(0.0,0.0,0.875,0.75)") || !mv->source().contains("vec4(8.0,4.0,0.0,0.0)")) {
    std::cerr << error << '\n';
    return 14;
  }

  const auto modern =
      output("uniform vec4 inputSize; uniform vec4 inputPixel; uniform vec4 inputClamp; uniform vec4 outputFrame; uniform float resolution;\n" + source,
             "vec2 pos = clamp(vTextureCoord + inputSize.zw, inputClamp.xy, inputClamp.zw); gl_FragColor = texture2D(uSampler, pos) * strength * resolution * outputFrame.z * inputPixel.z;");
  const auto mz = PIXIShim::compile(BackendType::Vulkan, Version::MZ, modern, 8, 4, values, error);
  if (!mz || !mz->source().contains("vec4(0.0625,0.125,0.9375,0.875)") || !mz->source().contains("vec4(8.0,4.0,0.125,0.25)") || !mz->source().contains("vec4(0.0,0.0,8.0,4.0)") ||
      PIXIShim::defaults(modern) != Json{{"strength", 0.0}} || !rejected(modern, values)) {
    std::cerr << error << '\n';
    return 15;
  }

  const auto tinted = output("#ifdef GL_ES\nprecision mediump float;\n#endif\n/* uniform vec3 ignore; */ uniform vec3 tint; uniform bool active;\n" + source,
                             "c.rgb *= tint; gl_FragColor = active ? c * strength : vec4(0.0);");
  const auto effect = PIXIShim::compile(BackendType::Vulkan, Version::MV, tinted, 8, 4, {{"strength", 0.5}, {"tint", {1.0, 0.5, 0.0}}, {"active", true}}, error);
  if (!effect || !effect->source().contains("vec3(1.0,0.5,0.0)") || effect->source().contains("ignore")) {
    std::cerr << error << '\n';
    return 16;
  }

  if (PIXIShim::compile(BackendType::Null, Version::MV, source, 8, 4, values, error) || error.empty()) {
    return 17;
  }

  // Exercise the constructs used by installed single-input MV filters with
  // original expressions. No game or DLC source is required for the test.
  const auto bands = output("uniform vec2 dimensions;\n" + source,
                            "float row = vTextureCoord.y * dimensions.y; float shift = 1.0 - strength; c.rgb *= 0.5 + 0.5 * cos(row + shift); c.rgb *= 1.0 - shift * 0.25; gl_FragColor = c;");
  const auto striped = PIXIShim::compile(BackendType::Vulkan, Version::MV, bands, 8, 4, {{"dimensions", {8, 4}}, {"strength", 0.5}}, error);
  if (!striped || !striped->source().contains("(1.0 - 0.5) * 0.25")) {
    std::cerr << error << '\n';
    return 22;
  }

  const auto body = output(source,
                           "vec2 point = gl_FragCoord.xy; float wave = 0.0; wave += ripple(point, strength); wave += ripple(point, strength + 0.25); "
                           "gl_FragColor = texture2D(uSampler, vTextureCoord + vec2(wave, 0.0));");
  const auto helpers = replace(body, "void main",
                               "const float period = 4.0; "
                               "float curve(float value) { value = max(value, 0.0); return cos(value / period); } "
                               "float ripple(vec2 pos, float gain) { float value = curve(gain * length(pos)); return value * 0.1; } "
                               "void main");
  const auto warped = PIXIShim::compile(BackendType::Vulkan, Version::MZ, helpers, 8, 4, values, error);
  if (!warped || PIXIShim::defaults(helpers) != Json{{"strength", 0.0}} || warped->source().contains('@') || warped->source().contains("gl_FragCoord") ||
      !warped->source().contains("(1.0 + 0.25) * length((uv * vec2(8.0,4.0)).xy)") || !warped->source().contains(" / 4.0")) {
    std::cerr << error << '\n';
    return 23;
  }

  const auto longFilter = std::string("//") + std::string(4200, ' ') + "\n" + source;
  const auto preserved = PIXIShim::compile(BackendType::Vulkan, Version::MV, longFilter, 8, 4, values, error);
  if (!preserved || preserved->source() != first->source()) {
    std::cerr << error << '\n';
    return 24;
  }

  return 0;
}
} // namespace

int main() {
  const auto bytes = glacier::Resource::read(":/assets/shaders/pixi/channel.glsl");
  if (!bytes || bytes->empty()) {
    return 1;
  }

  const std::string source(bytes->begin(), bytes->end());
  if (const int failure = validate(source)) {
    return failure;
  }

  return compileFilters(source);
}
