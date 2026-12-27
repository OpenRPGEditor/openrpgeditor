#include "Editor/Scripting/Bindings.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"

#include "glacier/core/Image.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;
using glacier::render::BackendType;
using ore::script::PluginUi;

bool writeResource(std::string_view resource, const fs::path& path) {
  const auto bytes = glacier::Resource::read(resource);
  if (!bytes || bytes->empty()) {
    return false;
  }

  std::ofstream file(path, std::ios::binary);
  file << std::string(bytes->begin(), bytes->end());
  file.close();
  return file.good();
}

struct Host {
  std::string path = "shader.glsl";
  unsigned handle{};
  unsigned foreign{};
  bool accepted{};
  std::string error;

  [[nodiscard]] std::string source() const {
    return path;
  }

  [[nodiscard]] unsigned previous() const {
    return foreign;
  }

  void record(unsigned value, bool applied, const std::string& message) {
    handle = value;
    accepted = applied;
    error = message;
  }
};

constexpr auto SCRIPT = R"(
void buildUi() {
  ui::imageButton("sample", "Test image", "image.png");
  uint shader = ui::registerShader(host::source());
  if (shader != 0) {
    ui::setImageEffect("sample", shader);
  }

  bool accepted = false;
  if (host::previous() != 0) {
    accepted = ui::setImageEffect("sample", host::previous());
  }

  host::record(shader, accepted, ui::shaderError());
}

void onUiEvent(const string &in id, const string &in action, const string &in value) {
  if (id == "sample") {
    ui::setImageEffect(id, 0);
  }
}
)";

constexpr auto PIXI_SCRIPT = R"(
#ifdef HAS_ORE_EFFECTS
#include "ore.effects"
#include "ore.effects"

pixi::Filter channels("channel.glsl", pixi::Version::MV);
bool active;

void buildUi() {
  pixi::Sprite photo("sample", "Photo", "image.png");
  channels.setFloat("strength", 0.75f);
  active = photo.setFilter(channels);
  host::record(0, active, ui::shaderError());
}

void onUiEvent(const string &in id, const string &in action, const string &in value) {
  if (id == "sample") {
    pixi::Sprite photo(id);
    if (active) {
      active = !photo.clearFilter();
      pixi::Filter late("channel.glsl");
      late.setFloat("strength", 1.0f);
      if (late.prepare(id)) {
        active = true;
      }
    } else {
      active = photo.setFilter(channels);
    }

    host::record(0, active, ui::shaderError());
  }
}
#endif
)";

constexpr auto TYPED_SCRIPT = R"(
#include "ore.effects"

class PhotoPlugin : EditorPlugin {
  void onLoad() {
    pixi::Sprite photo("sample", "Photo", "image.png");
    pixi::Filter filter("typed.glsl");
    pixi::Point center(0.25f, 0.5f);
    filter.setPoint("center", center);
    filter.setVec2("offset", 0.0f, 1.0f);
    filter.setInt("passes", 2);
    filter.setBool("enabled", true);
    filter.setVec3("tint", 1.0f, 0.5f, 0.25f);
    filter.setVec4("frame", 0.0f, 0.0f, 1.0f, 1.0f);
    filter.setFloat("strength", 0.5f);
    bool applied = filter.prepare("sample") && photo.setFilter(filter);
    host::record(0, applied, ui::shaderError());
  }
}
)";

constexpr auto BUDGET_SCRIPT = R"(
#include "ore.effects"
void buildUi() {
  pixi::Sprite photo("sample", "Photo", "image.png");
  pixi::Filter bad("../outside.glsl");
  for (int count = 0; count < 4; ++count) {
    bad.prepare("sample");
    ui::registerShader("missing.glsl");
  }

  pixi::Filter channels("channel.glsl");
  channels.setFloat("strength", 1.0f);
  bool applied = photo.setFilter(channels);
  host::record(0, applied, ui::shaderError());
}
)";

constexpr auto SIZE_SCRIPT = R"(
#include "ore.effects"
void buildUi() {
  pixi::Sprite photo("sample", "Photo", "image.png");
  pixi::Sprite small("small", "Small", "small.png");
  pixi::Filter filter("channel.glsl");
  filter.setFloat("strength", 1.0f);
  bool ok = photo.setFilter(filter) && !small.setFilter(filter) && photo.setTexture("small.png");
  host::record(0, ok, ui::shaderError());
}
)";

constexpr auto INVALID_SCRIPT = R"(
#include "ore.effects"
void buildUi() {
  pixi::Sprite photo("sample", "Photo", "image.png");
  pixi::Filter filter(host::source());
  filter.setFloat("strength", 1.0f);
  bool applied = photo.setFilter(filter);
  host::record(0, applied, ui::shaderError());
}
)";

constexpr auto NATIVE_SCRIPT = R"(
void buildUi() {
  ui::imageButton("sample", "Photo", "image.png");
  dictionary values;
  values.set("strength", double(0.25));
  uint handle = ui::registerPixiFilter("sample", "channel.glsl", 4, values);
  bool applied = handle != 0 && ui::setImageEffect("sample", handle);
  bool rejected = ui::registerPixiFilter("missing", "channel.glsl", 4, values) == 0 &&
                  ui::registerPixiFilter("sample", "channel.glsl", 0, values) == 0;
  values.set("strength", "invalid");
  rejected = rejected && ui::registerPixiFilter("sample", "channel.glsl", 4, values) == 0;
  array<float> large(5);
  values.set("strength", large);
  rejected = rejected && ui::registerPixiFilter("sample", "channel.glsl", 4, values) == 0;
  values.set("strength", true);
  rejected = rejected && ui::registerPixiFilter("sample", "channel.glsl", 4, values) == 0;
  host::record(handle, applied && rejected, ui::shaderError());
}
)";

const glacier::Image& icon(PluginUi& panel) {
  static const glacier::Image empty;
  const auto* button = dynamic_cast<const glacier::PushButton*>(panel.view().widget("sample"));
  return button != nullptr ? button->icon() : empty;
}

void clickSample(PluginUi& panel) {
  const auto bounds = panel.view().widget("sample")->geometry();
  for (const auto type : {glacier::render::InputEventType::MouseDown, glacier::render::InputEventType::MouseUp}) {
    panel.handleEvent({.type = type, .x = bounds.x + (bounds.width * .5F), .y = bounds.y + (bounds.height * .5F), .button = 1});
  }
}

int exercisePixi(const fs::path& folder, Host& host, const PluginUi::RegisterBindings& bind) {
  const auto bytes = glacier::Resource::read(":/assets/shaders/pixi/channel.glsl");
  if (!bytes || bytes->empty() || !writeResource(":/assets/shaders/pixi/channel.glsl", folder / "channel.glsl") || !writeResource(":/assets/icons/castle.png", folder / "small.png")) {
    return 14;
  }

  std::ofstream typed(folder / "typed.glsl", std::ios::binary);
  typed << "uniform vec4 inputSize; uniform vec2 center; uniform vec2 offset; uniform int passes; uniform bool enabled; uniform vec3 tint; uniform vec4 frame;\n";
  typed << std::string(bytes->begin(), bytes->end());
  typed.close();
  if (!typed.good()) {
    return 15;
  }

  // A plugin cannot shadow the built-in library. Offline compilation also
  // resolves it without a project, an installation or shader permission.
  std::ofstream(folder / "ore.effects") << "invalid local replacement";
  PluginUi panel;
  panel.setGeometry({.x = 0, .y = 0, .width = 640, .height = 320});
  std::string bytecode;
  if (!panel.compileScript(PIXI_SCRIPT, {}, bytecode, bind) || bytecode.empty() || !panel.compileScript(TYPED_SCRIPT, {}, bytecode, bind)) {
    return 16;
  }

  for (const auto backend : {PluginUi::ShaderBackend{}, PluginUi::ShaderBackend{BackendType::Null}}) {
    host = {};
    if (!panel.loadScript(PIXI_SCRIPT, bind, folder, {}, {}, backend) || host.accepted || host.error.empty() || icon(panel).isNull() || icon(panel).effect()) {
      return 17;
    }
  }

  std::error_code error;
  fs::create_symlink(folder / "channel.glsl", folder / "channel-link.glsl", error);
  for (const auto* path : {"../channel.glsl", ":/assets/shaders/pixi/channel.glsl", "image.png", "channel-link.glsl", "oversize.glsl", "invalid.glsl"}) {
    host = {};
    host.path = path;
    if (!panel.loadScript(INVALID_SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.accepted || host.error.empty() || icon(panel).effect()) {
      return 18;
    }
  }

  host = {};
  if (!panel.loadScript(BUDGET_SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.accepted || !host.error.contains("eight") || icon(panel).effect()) {
    return 19;
  }

  host = {};
  if (!panel.loadScript(PIXI_SCRIPT, bind, folder, {}, {}, BackendType::Vulkan)) {
    return 20;
  }

  if (!host.accepted || !host.error.empty() || !icon(panel).effect() || !icon(panel).effect()->source().contains("0.75")) {
    return 22;
  }

  const std::weak_ptr<const glacier::render::ImageEffect> filter = icon(panel).effect();
  clickSample(panel);
  if (host.accepted || host.error.empty() || icon(panel).effect() || filter.expired()) {
    return 23;
  }

  clickSample(panel);
  if (!host.accepted || icon(panel).effect() != filter.lock()) {
    return 24;
  }

  host = {};
  if (!panel.loadScript(TYPED_SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || !filter.expired() || !host.accepted || !host.error.empty() || !icon(panel).effect()) {
    return 25;
  }

  host = {};
  if (!panel.loadScript(SIZE_SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || !host.accepted || icon(panel).isNull() || icon(panel).effect()) {
    return 26;
  }

  host = {};
  if (!panel.loadScript(NATIVE_SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.handle == 0 || !host.accepted || host.error.empty() || !icon(panel).effect()) {
    return 27;
  }

  host.foreign = host.handle;
  PluginUi other;
  if (!other.loadScript(SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.handle == 0 || host.accepted || host.foreign == host.handle || host.error.empty() || !icon(other).effect()) {
    return 28;
  }

  return 0;
}

int exercise(const fs::path& folder) {
  if (!glacier::Resource::exists(":/assets/shaders/ui.vert") || !glacier::Resource::exists(":/assets/shaders/ui.frag") || !writeResource(":/assets/shaders/monochrome.glsl", folder / "shader.glsl") ||
      !writeResource(":/assets/icons/glacier.png", folder / "image.png")) {
    return 3;
  }

  Host host;
  const auto bind = [&](ore::script::Bindings& api) {
    api.scope("host").method("source", host, &Host::source).method("previous", host, &Host::previous).method("record", host, &Host::record);
  };
  PluginUi panel;
  panel.setGeometry({.x = 0, .y = 0, .width = 640, .height = 320});
  if (!panel.loadScript(SCRIPT, bind, folder) || host.handle != 0 || host.error.empty() || icon(panel).isNull() || icon(panel).effect()) {
    return 4;
  }

  if (!panel.loadScript(SCRIPT, bind, folder, {}, {}, BackendType::Null) || host.handle != 0 || host.error.empty() || icon(panel).isNull() || icon(panel).effect()) {
    return 5;
  }

  std::ofstream(folder / "oversize.glsl") << std::string(glacier::render::ImageEffect::MAX_SOURCE_BYTES + 1, ' ');
  std::ofstream(folder / "invalid.glsl") << "invalid";
  std::error_code error;
  fs::create_symlink(folder / "shader.glsl", folder / "link.glsl", error);
  for (const auto* path : {"../shader.glsl", "/shader.glsl", ":/assets/shaders/monochrome.glsl", "oversize.glsl", "image.png", "invalid.glsl", "link.glsl"}) {
    host.path = path;
    if (!panel.loadScript(SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.handle != 0 || host.error.empty() || icon(panel).isNull() || icon(panel).effect()) {
      return 6;
    }
  }

  if (const int failure = exercisePixi(folder, host, bind)) {
    return failure;
  }

  host = {};
  host.path = "shader.glsl";
  if (!panel.loadScript(SCRIPT, bind, folder, {}, {}, BackendType::Vulkan)) {
    return 7;
  }

  if (host.handle == 0 || !host.error.empty() || !icon(panel).effect()) {
    return 9;
  }

  const std::weak_ptr<const glacier::render::ImageEffect> original = icon(panel).effect();
  host.foreign = host.handle;
  PluginUi second;
  if (!second.loadScript(SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.handle == 0 || host.foreign == host.handle || host.accepted || host.error.empty() || !icon(second).effect()) {
    return 10;
  }

  if (panel.loadScript("invalid script", bind, folder, {}, {}, BackendType::Vulkan) || original.expired() || icon(panel).effect() != original.lock()) {
    return 11;
  }

  if (!panel.loadScript(SCRIPT, bind, folder, {}, {}, BackendType::Vulkan) || host.handle == 0 || host.foreign == host.handle || host.accepted || host.error.empty() || !icon(panel).effect() ||
      !original.expired()) {
    return 12;
  }

  clickSample(panel);

  return !icon(panel).isNull() && !icon(panel).effect() ? 0 : 13;
}
} // namespace

int main(int argc, const char* const* argv) {
  if (argc != 2) {
    return 1;
  }

  const fs::path root(argv[1]);
  const auto plugins = ore::script::PluginPaths::user();
  const auto relative = plugins.lexically_relative(root);
  if (!root.is_absolute() || relative.empty() || *relative.begin() == "..") {
    return 2;
  }

  std::error_code error;
  const auto folder = plugins / std::format("sample-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (!fs::create_directories(folder, error)) {
    return 2;
  }

  const auto result = exercise(folder);
  fs::remove_all(folder, error);
  return result;
}
