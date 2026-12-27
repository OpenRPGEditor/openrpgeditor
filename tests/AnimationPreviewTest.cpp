#include "Editor/Graphics/AnimationPreview.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Graphics/EffectLifetime.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <array>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <string>
#if ORE_EFFECT_SPRITES
#include "Editor/Graphics/EffectAnimation.hpp"
#include "Editor/Graphics/EffectSpriteRenderer.hpp"
#include <Effekseer/Effekseer.Base.Pre.h>
#include <Effekseer/Effekseer.Effect.h>
#include <Effekseer/Effekseer.Manager.h>
#include <Effekseer/Renderer/Effekseer.SpriteRenderer.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;
namespace render = glacier::render;
using Json = nlohmann::ordered_json;
using Pixels = std::vector<std::uint8_t>;

constexpr glacier::Rect PANEL{.x = 73, .y = 41, .width = 420, .height = 346};
constexpr std::uint32_t WIDTH = 640;
constexpr std::uint32_t HEIGHT = 480;

struct Preview {
  editor::AnimationTimeline timeline;
  editor::AnimationPreview view{timeline};
  glacier::Theme theme = glacier::Theme::dark();

  Preview() {
    view.setGeometry(PANEL);
  }

  void set(const fs::path& root, const Json& record) {
    timeline.setRecord(record);
    view.setRecord(root, record);
  }

  bool paint(render::Renderer& renderer, int frame) {
    timeline.setFrame(frame);
    renderer.beginFrame(theme);
    const auto clip = renderer.currentClipRect();
    view.render(renderer, theme);
    const bool restored = renderer.currentClipRect() == clip;
    renderer.endFrame(false);
    return restored;
  }

  bool capture(render::Renderer& renderer, int frame, Pixels& pixels) {
    std::uint32_t cols{};
    std::uint32_t rows{};
    return paint(renderer, frame) && view.ready() && renderer.window().readPixelsRGBA8(pixels, cols, rows) && cols == WIDTH && rows == HEIGHT &&
           pixels.size() == static_cast<std::size_t>(cols) * rows * 4;
  }
};

// The widget and timeline remain usable with missing assets or a runtime-free build.
bool synthetic(render::Renderer& renderer) {
  Preview preview;
  Json record = {
      {"id", 1},
      {"effectName", "../invalid"},
      {"soundTimings", Json::array({nullptr, {{"frame", 7}}})},
      {"flashTimings", Json::array({{{"frame", 2}, {"duration", 8}, {"color", {255, 0, 0, 255}}}})},
  };
  preview.set({}, record);
  if (preview.view.ready() || preview.view.toolTip().empty() || preview.view.effectFrames() != 0) {
    return false;
  }

  preview.timeline.setPlaying(true);
  if (!preview.paint(renderer, 8) || !preview.timeline.isPlaying() || !preview.paint(renderer, 10) || preview.timeline.isPlaying()) {
    return false;
  }

  preview.timeline.setPlaying(true);
  if (preview.timeline.frame() != 0) {
    return false;
  }

  record.at("flashTimings").push_back({{"frame", 4}, {"duration", 2}, {"color", {0, 0, 255, 255}}});
  preview.set({}, record);
  preview.timeline.setPlaying(true);

  if (!preview.paint(renderer, 5) || !preview.timeline.isPlaying() || !preview.paint(renderer, 6) || preview.timeline.isPlaying()) {
    return false;
  }

  preview.set({}, Json{{"id", 2}, {"effectName", ""}});
  preview.timeline.setLooping(true);
  preview.timeline.setPlaying(true);

  if (!preview.paint(renderer, 0) || preview.timeline.isPlaying()) {
    return false;
  }

  preview.timeline.setLooping(false);
  record.emplace("frames", Json::array({Json::array(), Json::array()}));
  record.emplace("timings", Json::array({{{"frame", 0}, {"flashScope", 2}, {"flashDuration", 1}, {"flashColor", {255, 0, 0, 255}}}}));
  preview.set({}, record);
  if (!preview.view.ready() || preview.view.effectLifetime() != editor::EffectLifetime{} || !preview.view.toolTip().empty() || preview.timeline.isPlaying() || !preview.paint(renderer, 0) ||
      !preview.paint(renderer, 1)) {
    return false;
  }

  const auto showsFlash = [&] {
    const auto flash = glacier::Color::rgba(1.F, 0.F, 0.F, .75F).toABGR32();
    return std::ranges::any_of(renderer.drawList().vertices, [flash](const auto& vertex) {
      return vertex.colorABGR == flash;
    });
  };

  preview.timeline.setAllTracksVisible(false);
  if (!preview.timeline.playback().hiddenFlashes.contains(0) || !preview.paint(renderer, 0) || !showsFlash()) {
    return false;
  }

  preview.timeline.setPlaying(true);
  if (!preview.paint(renderer, 0) || showsFlash()) {
    return false;
  }

  preview.timeline.setPlaying(false);
  if (!preview.paint(renderer, 0) || !showsFlash() || !preview.timeline.playback().hiddenFlashes.contains(0)) {
    return false;
  }

  record.at("frames") = Json::array({false});
  preview.set({}, record);
  return !preview.view.ready() && !preview.view.toolTip().empty() && preview.paint(renderer, 0);
}

bool clippedChange(const Pixels& first, const Pixels& last) {
  bool changed = false;
  for (std::uint32_t row = 0; row < HEIGHT; ++row) {
    for (std::uint32_t col = 0; col < WIDTH; ++col) {
      const auto index = ((row * WIDTH) + col) * 4;
      if (std::equal(first.data() + index, first.data() + index + 4, last.data() + index)) {
        continue;
      }

      if (!PANEL.contains({.x = static_cast<float>(col), .y = static_cast<float>(row)})) {
        return false;
      }

      changed = true;
    }
  }

  return changed;
}

// Difference two frames to isolate the moving effect from the stationary
// target, frame border and title. Use RGB energy so a faint edge cannot
// shift the measured motion by a full pixel.
std::optional<glacier::Vec2> motionCenter(const Pixels& first, const Pixels& last) {
  double total = 0;
  double weightedX = 0;
  double weightedY = 0;

  for (std::uint32_t row = 0; row < HEIGHT; ++row) {
    for (std::uint32_t col = 0; col < WIDTH; ++col) {
      const auto index = ((row * WIDTH) + col) * 4;
      int weight = 0;

      for (std::uint32_t channel = 0; channel < 3; ++channel) {
        const int delta = static_cast<int>(first.at(index + channel)) - static_cast<int>(last.at(index + channel));
        weight += delta * delta;
      }

      total += weight;
      weightedX += static_cast<double>(col) * weight;
      weightedY += static_cast<double>(row) * weight;
    }
  }

  if (total == 0) {
    return {};
  }

  return glacier::Vec2{.x = static_cast<float>(weightedX / total), .y = static_cast<float>(weightedY / total)};
}

bool editorOffsets(render::Renderer& renderer, const fs::path& root, Json record) {
  Preview preview;
  record.update(Json{{"flashTimings", Json::array()}, {"displayType", 2}});
  const auto sample = [&](int offset, bool bottom) -> std::optional<glacier::Vec2> {
    record.update(Json{{"offsetX", offset}, {"offsetY", offset}, {"alignBottom", bottom}});
    preview.set(root, record);
    Pixels first;
    Pixels last;

    if (!preview.capture(renderer, 2, first) || !preview.capture(renderer, 5, last) || !clippedChange(first, last)) {
      return {};
    }

    return motionCenter(first, last);
  };

  const auto upper = sample(-96, false);
  const auto lower = sample(96, false);
  const auto feet = sample(96, true);

  if (!upper || !lower || !feet) {
    return false;
  }

  const auto moved = *lower - *upper;
  const auto anchor = *feet - *lower;
  if (moved.x <= 0 || moved.y <= 0 || std::abs(moved.x - moved.y) > 2 || std::abs(anchor.x) > 2 || anchor.y <= 0) {
    std::println(stderr, "Animation 1 moved by ({:.2f}, {:.2f}) on equal offsets and ({:.2f}, {:.2f}) on bottom alignment.", moved.x, moved.y, anchor.x, anchor.y);
    return false;
  }

  return true;
}

#if ORE_EFFECT_SPRITES
// The portable adapter must discard the whole batch if a lit material
// follows ordinary geometry, including any geometry collected before it.
bool rejectLitBatch(render::Renderer& renderer, Effekseer::Manager& manager, Effekseer::Effect& effect, editor::EffectSpriteRenderer& adapter, const editor::EffectAnimation& animation) {
  namespace ef = Effekseer;
  const auto sprites = manager.GetSpriteRenderer();
  if (!sprites || !adapter.error().empty()) {
    return false;
  }

  const auto capture = [&](Pixels& pixels) {
    std::uint32_t cols{};
    std::uint32_t rows{};
    renderer.endFrame(false);
    return renderer.window().readPixelsRGBA8(pixels, cols, rows) && cols == WIDTH && rows == HEIGHT;
  };

  Pixels blank;
  renderer.beginFrame(glacier::Theme::dark());
  if (!capture(blank)) {
    return false;
  }

  ef::NodeRendererDepthParameter depth{};
  ef::NodeRendererBasicParameter basic{};
  basic.MaterialType = ef::RendererMaterialType::Lighting;
  ef::SpriteRenderer::NodeParameter node{};
  node.EffectPointer = &effect;
  node.BasicParameterPtr = &basic;
  node.DepthParameterPtr = &depth;
  node.Billboard = ef::BillboardType::Fixed;
  node.IsRightHand = true;
  node.ZSort = ef::ZSortType::None;
  sprites->BeginRendering(node, 1, nullptr);
  sprites->EndRendering(node, nullptr);
  if (adapter.error().empty()) {
    return false;
  }

  Pixels rejected;
  renderer.beginFrame(glacier::Theme::dark());
  const bool drawn = adapter.draw(renderer, manager, animation);
  return capture(rejected) && !drawn && !adapter.error().empty() && rejected == blank;
}

// Render the same asymmetric track at one simulation time. The two viewers
// have opposite vertical projection signs, with identical X and UVs.
bool projectionParity(render::Renderer& renderer, const fs::path& root, const Json& record) {
  editor::EffectAnimation animation;
  if (!animation.load(root, record)) {
    return false;
  }

  std::unique_ptr<editor::EffectSpriteRenderer> sprites;
  auto manager = Effekseer::Manager::Create(4096);
  if (!manager) {
    return false;
  }

  sprites = std::make_unique<editor::EffectSpriteRenderer>(*manager.Get());
  const auto effect = Effekseer::Effect::Create(manager, animation.file.u16string().c_str());
  if (!sprites->load(effect, animation.file)) {
    return false;
  }

  const auto handle = manager->Play(effect, 0, 0, 0);
  if (handle < 0) {
    return false;
  }

  manager->SetRandomSeed(handle, 1);
  manager->SetScale(handle, animation.scale, animation.scale, animation.scale);
  manager->SetRotation(handle, animation.x, animation.y, animation.z);
  manager->SetSpeed(handle, animation.speed);
  manager->Update(0.F);

  for (int tick = 0; tick < 4; ++tick) {
    manager->Update();
  }

  const auto capture = [&](bool embedded, Pixels& pixels) {
    renderer.beginFrame(glacier::Theme::dark());
    const bool drawn =
        embedded ? sprites->drawIn(renderer, *manager.Get(), animation, {.x = 0, .y = 0, .width = WIDTH, .height = HEIGHT}, HEIGHT, 0) : sprites->draw(renderer, *manager.Get(), animation);
    renderer.endFrame(false);
    std::uint32_t cols{};
    std::uint32_t rows{};
    return drawn && renderer.window().readPixelsRGBA8(pixels, cols, rows) && cols == WIDTH && rows == HEIGHT && pixels.size() == static_cast<std::size_t>(WIDTH) * HEIGHT * 4;
  };

  Pixels game;
  Pixels database;
  if (!capture(false, game) || !capture(true, database)) {
    std::println(stderr, "Animation 6 failed to draw. {}", sprites->error());
    return false;
  }

  std::uint64_t direct = 0;
  std::uint64_t reflected = 0;
  constexpr std::size_t stride = static_cast<std::size_t>(WIDTH) * 4;
  for (std::size_t row = 0; row < HEIGHT; ++row) {
    for (std::size_t col = 0; col < stride; ++col) {
      const int value = game.at((row * stride) + col);
      direct += std::abs(value - database.at((row * stride) + col));
      reflected += std::abs(value - database.at(((HEIGHT - 1 - row) * stride) + col));
    }
  }

  // Allow small rasterization differences at the edges of triangles.
  if (direct == 0 || reflected * 5 >= direct) {
    std::println(stderr, "Animation 6 projection mismatch. Direct pixel error {}, reflected error {}.", static_cast<unsigned long long>(direct), static_cast<unsigned long long>(reflected));
    return false;
  }

  return rejectLitBatch(renderer, *manager.Get(), *effect.Get(), *sprites, animation);
}
#endif

// HitPhysical has 16 authored ticks at both scales. MZ starts the handle
// after updating Effekseer, so its first elapsed tick is the next frame.
bool lifetime(render::Renderer& renderer, const fs::path& root, Json record) {
  using Lifetime = editor::EffectLifetime;
  using Kind = Lifetime::Kind;
  constexpr Lifetime authored{.kind = Kind::Fixed, .minTicks = 16, .maxTicks = 16};
  Preview preview;
  const auto check = [&](int scale, int speed, int frames) {
    record.update(Json{{"scale", scale}, {"speed", speed}});
    preview.set(root, record);
    const auto report = [&](std::string_view stage) {
      const auto current = preview.view.effectLifetime();
      std::cerr << "HitPhysical " << stage << " at scale " << scale << "% and speed " << speed << "%, playhead " << preview.timeline.frame() << ", authored " << current.minTicks << " to "
                << current.maxTicks << ", measured " << current.frames << ", expected end " << frames << ". " << preview.view.toolTip() << '\n';
      return false;
    };

    if (preview.view.effectLifetime() != authored || preview.view.effectFrames() != 0) {
      return report("metadata");
    }

    // A paused preview can finish measuring without moving the timeline.
    for (int pass = 0; pass < 32 && preview.view.effectFrames() == 0; ++pass) {
      if (!preview.paint(renderer, 0)) {
        return report("paused draw");
      }
    }

    const Lifetime measured{.kind = Kind::Measured, .minTicks = 16, .maxTicks = 16, .frames = frames};
    if (preview.timeline.frame() != 0 || preview.view.effectLifetime() != measured) {
      return report("paused measurement");
    }

    if (!preview.paint(renderer, 600) || preview.view.effectLifetime() != measured) {
      return report("completion");
    }

    if (!preview.paint(renderer, 0) || preview.view.effectLifetime() != measured) {
      return report("rewind");
    }

    return true;
  };

  // These are the first inactive handle ticks in MZ 1.10.0, measured at
  // both scales. The 30-frame target flash has its own completion time.
  if (!check(50, 100, 22) || !check(50, 50, 38) || !check(100, 100, 22) || !check(100, 50, 38)) {
    return false;
  }

  preview.view.clear();
  return preview.view.effectFrames() == 0;
}

// Run against the same stock project as the command-line effect tests. Remove
// timed flashes so a changing battler cannot stand in for a missing effect.
bool projectEffects(render::Renderer& renderer, const fs::path& root) {
  const auto records = rpgm::databaseValue(root / rpgm::files::projectRelative(rpgm::files::ANIMATIONS));
  if (!records.is_array() || records.size() <= 42) {
    return false;
  }
#if ORE_EFFECT_SPRITES
  if (!projectionParity(renderer, root, records.at(6))) {
    return false;
  }
#endif

  if (!lifetime(renderer, root, records.at(1)) || !editorOffsets(renderer, root, records.at(1))) {
    return false;
  }

  Preview preview;

  struct Example {
    std::size_t id;
    int first;
    int last;
  };

  constexpr std::array examples{
      Example{.id = 1, .first = 2, .last = 5},
      Example{.id = 3, .first = 2, .last = 4},
      Example{.id = 6, .first = 2, .last = 4},
      Example{.id = 42, .first = 8, .last = 24},
  };
  for (const auto& example : examples) {
    auto record = records.at(example.id);
    if (!record.is_object()) {
      return false;
    }

    record.update(Json{{"flashTimings", Json::array()}});
    preview.set(root, record);
    Pixels first;
    Pixels last;
    Pixels rewind;
    if (!preview.capture(renderer, example.first, first) || !preview.capture(renderer, example.last, last) || !clippedChange(first, last) || !preview.capture(renderer, example.first, rewind) ||
        first != rewind) {
      std::println(stderr, "Animation {} failed its clipped playback or rewind check. {}", example.id, preview.view.toolTip());
      return false;
    }
  }

  // Heal One 2 uses a textured sphere. Reopening it must share the color
  // image with its previous instance and release the final reference.
  auto& resources = *ResourceManager::instance();
  const auto before = resources.cacheStats();
  preview.view.clear();
  preview.set(root, records.at(42));
  // Native dependencies are uploaded by the active graphics context.
  if (!preview.paint(renderer, 0)) {
    return false;
  }

  const auto after = resources.cacheStats();
  if (!preview.view.ready() || after.hits <= before.hits || after.misses != before.misses || after.entries != before.entries) {
    std::println(stderr, "Animation 42 failed to reuse its particle textures.");
    return false;
  }

  preview.view.clear();
  resources.setCacheLimits({.entries = 0, .bytes = 0});
  if (resources.cacheStats().entries != 0) {
    std::println(stderr, "Closing the preview retained animation textures.");
    return false;
  }

  return true;
}

// Exercise all supplied MZ records, including late particle emitters and
// model/track combinations that do not occur in the pixel comparison cases.
bool projectCatalog(render::Renderer& renderer, const fs::path& root) {
  const auto records = rpgm::databaseValue(root / rpgm::files::projectRelative(rpgm::files::ANIMATIONS));
  if (!records.is_array()) {
    return false;
  }

  Preview preview;
  int checked = 0;
  int failed = 0;

  for (std::size_t index = 0; index < records.size(); ++index) {
    const auto& record = records.at(index);
    const auto effect = record.find("effectName");
    if (record.contains("frames") || effect == record.end() || !effect->is_string() || effect->get_ref<const std::string&>().empty()) {
      continue;
    }

    int end = 16;
    for (const char* name : {"soundTimings", "flashTimings"}) {
      const auto track = record.find(name);
      if (track == record.end() || !track->is_array()) {
        continue;
      }

      for (const auto& key : *track) {
        const auto frame = key.find("frame");
        if (frame != key.end() && frame->is_number_integer() && *frame >= 0 && *frame < 999) {
          end = std::max(end, frame->get<int>());
        }
      }
    }

    ++checked;
    preview.set(root, record);

    for (const int frame : {0, 4, end / 2, end}) {
      if (!preview.view.ready() || !preview.paint(renderer, frame) || !preview.view.ready()) {
        std::println(stderr, "Animation {} ({}), frame {} failed. {}", index, effect->get_ref<const std::string&>(), frame + 1, preview.view.toolTip());
        ++failed;
        break;
      }
    }
  }

  std::println(stderr, "Checked {} MZ effects, {} failed.", checked, failed);
  return checked > 0 && failed == 0;
}
} // namespace

int main(int argc, char* const* argv) {
  const glacier::Application app("AnimationPreviewTest");
  const auto backend = argc > 1 ? render::defaultBackend() : render::BackendType::Null;
  render::Renderer renderer({.backend = backend, .initialWidth = WIDTH, .initialHeight = HEIGHT});
  if (!renderer.isValid()) {
    std::println(stderr, "{}", renderer.lastError());
    return 1;
  }

  if (!synthetic(renderer)) {
    return 2;
  }

  if (argc > 2 && std::string_view(argv[2]) == "--catalog") {
    return projectCatalog(renderer, argv[1]) ? 0 : 4;
  }

  if (argc > 1 && !projectEffects(renderer, argv[1])) {
    return 3;
  }

  return 0;
}
