#include "Editor/Graphics/AnimationPreview.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/Globals.hpp"
#include "Editor/Database/AnimationActions.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Graphics/AnimationAudio.hpp"
#include "Editor/Graphics/AnimationPlayback.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Graphics/CellAnimation.hpp"
#include "Editor/Graphics/CheckerboardPattern.hpp"
#include "Editor/Graphics/FlashScopePriv.hpp"
#include "Editor/Map/Checkerboard.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include <cmath>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <utility>
#if ORE_EFFECT_SPRITES
#include "Editor/Graphics/EffectAnimation.hpp"
#include "Editor/Graphics/EffectLifetime.hpp"
#include "Editor/Graphics/EffectLifetimePriv.hpp"
#include "Editor/Graphics/EffectSpriteRenderer.hpp"
#include <Effekseer/Effekseer.Base.Pre.h>
#include <Effekseer/Effekseer.Effect.h>
#include <Effekseer/Effekseer.Manager.h>
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <ranges>
#include <string>
#include <vector>

namespace editor {
namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Color;
using glacier::Image;
using glacier::Rect;
using glacier::Theme;
using glacier::tr;

namespace {
using Json = nlohmann::ordered_json;
namespace fs = std::filesystem;

const Json& field(const Json& value, const char* name) {
  static const Json missing;
  const auto it = value.find(name);
  return it == value.end() ? missing : *it;
}

int number(const Json& value, int fallback = 0) {
  if (!value.is_number()) {
    return fallback;
  }

  const auto scalar = value.get<double>();
  return scalar >= -1000000 && scalar <= 1000000 ? static_cast<int>(scalar) : fallback;
}

int cellOffset(const Json& data, std::size_t index) {
  return index < data.size() ? number(data.at(index)) : 0;
}

std::string assetName(const Json& object, const char* key) {
  const auto& value = field(object, key);
  if (!value.is_string()) {
    return {};
  }

  const auto result = value.get<std::string>();
  return ResourceManager::validSheetName(result) ? result : std::string{};
}

struct Flash {
  int frame;
  int duration;
  FlashScope scope;
  Color color;
  std::size_t source;
};

#if ORE_EFFECT_SPRITES
class ParticlePlayer {
  // The adapter must outlive the manager and all its node renderers.
  std::unique_ptr<EffectSpriteRenderer> m_sprites;
  Effekseer::ManagerRef m_manager;
  Effekseer::EffectRef m_effect;
  Effekseer::Handle m_handle = -1;
  EffectAnimation m_animation;
  effect::LifetimeProbe m_probe;
  static constexpr int CAPACITY = 4000;
  int m_frame = -1;

public:
  [[nodiscard]] EffectLifetime lifetime() const noexcept {
    return m_probe.lifetime();
  }

  std::string load(const EffectAnimation& animation) {
    m_animation = animation;
    m_manager = Effekseer::Manager::Create(CAPACITY);
    if (!m_manager) {
      return tr("Could not initialize Effekseer.");
    }

    m_sprites = std::make_unique<EffectSpriteRenderer>(*m_manager.Get());
    m_effect = Effekseer::Effect::Create(m_manager, m_animation.file.u16string().c_str());
    if (!m_sprites->load(m_effect, m_animation.file)) {
      return m_sprites->error().empty() ? tr("Could not load the particle effect.") : m_sprites->error();
    }

    m_probe.load(m_effect);
    return {};
  }

  bool seek(int frame) {
    // Recreate the same particles on a backwards seek. Forward scrubs use
    // the same discrete 60 Hz steps as continuous playback.
    if (m_frame < 0 || frame < m_frame) {
      if (m_handle >= 0) {
        effect::retirePlayback(*m_manager.Get(), m_handle);
      }

      m_handle = effect::startPlayback(*m_manager.Get(), m_effect, m_animation, 1);
      if (m_handle < 0) {
        return false;
      }

      m_probe.restart(true);
      m_frame = 0;
    }

    while (m_frame < frame && active()) {
      m_manager->Update();
      ++m_frame;
    }

    m_probe.advance(m_effect, m_animation, 1, CAPACITY, m_frame, active());
    m_frame = frame;
    return true;
  }

  [[nodiscard]] bool active() const {
    return m_manager->Exists(m_handle);
  }

  std::string draw(render::Renderer& renderer, Rect viewport, float height, float anchorY) {
    if (!m_sprites->drawIn(renderer, *m_manager.Get(), m_animation, viewport, height, anchorY)) {
      return m_sprites->error().empty() ? tr("Could not draw the particle effect.") : m_sprites->error();
    }

    return {};
  }
};
#endif
} // namespace

struct AnimationPreview::State {
  fs::path project;
  Json record;
  std::string error;
  bool cells{};
  CellAnimation animation;

  struct Layout {
    Rect viewport;
    Rect strip;
    int count{};
  };

  [[nodiscard]] Layout layout(Rect bounds) const {
    const float stripHeight = cells && bounds.height >= 104.F ? 40.F : 0.F;
    const float scale = std::min((bounds.width - 12.F) / width, (bounds.height - 34.F - stripHeight) / height);
    const float span = width * scale;
    const float extent = height * scale;
    const int count = std::max(0, static_cast<int>((bounds.width - 56.F) / 36.F));
    return {
        .viewport = {.x = bounds.x + ((bounds.width - span) / 2.F), .y = bounds.y + ((bounds.height - stripHeight - extent) / 2.F) + 11.F, .width = span, .height = extent},
        .strip = {.x = bounds.x + 6.F, .y = bounds.bottom() - 42.F, .width = bounds.width - 12.F, .height = stripHeight},
        .count = count,
    };
  }

  struct Pattern {
    int index;
    Rect uv;
  };

  std::vector<Pattern> patterns;
  int first{};
  int brush{-1};
  int selected{-1};
  int dragging{-1};
  int dragFrame{-1};
  glacier::Vec2 offset{};
  glacier::Vec2 position{};

  void collectPatterns() {
    constexpr int cellSize = AnimationActions::CellSource::SIZE;
    int start = 0;
    for (const auto& sheet : animation.sheets()) {
      const auto cols = static_cast<float>(sheet.width());
      const auto rows = static_cast<float>(sheet.height());
      for (int cell = 0; cell < 100; ++cell) {
        const int left = (cell % 5) * cellSize;
        const int top = (cell / 5) * cellSize;
        if (left + cellSize <= sheet.width() && top + cellSize <= sheet.height()) {
          patterns.push_back({.index = start + cell, .uv = {.x = static_cast<float>(left) / cols, .y = static_cast<float>(top) / rows, .width = cellSize / cols, .height = cellSize / rows}});
        }
      }

      start += 100;
    }
  }

  [[nodiscard]] Rect component(Rect viewport, int frame, int slot) const {
    const auto& frames = field(record, "frames");
    if (frame < 0 || frame >= std::ssize(frames) || slot < 0 || std::cmp_greater_equal(slot, CellAnimation::LAYER_COUNT)) {
      return {};
    }

    const auto& row = frames.at(frame);
    if (!row.is_array() || slot >= std::ssize(row)) {
      return {};
    }

    const auto& data = row.at(slot);
    if (!data.is_array() || data.empty() || number(data.at(0), -1) < 0) {
      return {};
    }

    const float scale = viewport.width / width;
    const float zoom = data.size() > 3 ? static_cast<float>(number(data.at(3), 100)) / 100.F : 1.F;
    const float side = std::max(10.F, scale * AnimationActions::CellSource::SIZE * zoom);
    const CellAnimation::Target target{.image = enemy, .flash = {}, .hidden = false};
    const float centerX = viewport.x + (viewport.width / 2.F) + (scale * static_cast<float>(cellOffset(data, 1)));
    const float centerY = viewport.y + (scale * static_cast<float>(animation.anchorY(&target) + cellOffset(data, 2)));
    return {.x = centerX - (side / 2.F), .y = centerY - (side / 2.F), .width = side, .height = side};
  }

  void drawStrip(render::Renderer& renderer, const Layout& area, const Theme& theme) {
    if (area.strip.height == 0 || area.count == 0 || patterns.empty()) {
      return;
    }

    const auto& colors = theme.palette;
    const int total = static_cast<int>(patterns.size());
    first = std::clamp(first, 0, std::max(0, total - area.count));
    const Rect left{.x = area.strip.x, .y = area.strip.y, .width = 22, .height = 36};
    const Rect right{.x = area.strip.right() - 22, .y = left.y, .width = 22, .height = 36};
    renderer.drawCenteredText(left, "<", first > 0 ? colors.textPrimary : colors.border);
    renderer.drawCenteredText(right, ">", first + area.count < total ? colors.textPrimary : colors.border);
    for (int slot = 0; slot < area.count && first + slot < total; ++slot) {
      const auto& pattern = patterns.at(first + slot);
      const Rect box{.x = left.right() + (36.F * static_cast<float>(slot)), .y = left.y, .width = 34, .height = 34};
      paintCheckerboard(renderer, box, box);
      renderer.drawImageRegion(box, animation.sheets().at(pattern.index / 100), pattern.uv);
      renderer.drawRect(box, Color::rgba(0, 0, 0, 0), brush == pattern.index ? colors.accent : colors.border, 2.F, brush == pattern.index ? 2.F : 1.F);
    }
  }

  float cachedScale{};
  int cachedFrame = -1;
  std::optional<Color> cachedCheck;
  Color cachedBase;
  Color cachedTarget;
  Image cellFrame;
  float width = CellAnimation::WIDTH;
  float height = CellAnimation::HEIGHT;
  Image floor;
  Image wall;
  Image enemy;
  Image silhouette;
  AnimationAudio audio;
  std::vector<Flash> flashes;
  int lastTiming = 0;
#if ORE_EFFECT_SPRITES
  EffectAnimation effect;
  bool reported{};
  ParticlePlayer particles;
#endif

  [[nodiscard]] bool ready() const noexcept {

    return error.empty();
  }

  void loadTimings() {
    audio.load(project, record);
    lastTiming = audio.lastFrame();
    const auto& flashTrack = field(record, cells ? "timings" : "flashTimings");
    if (!flashTrack.is_array()) {
      return;
    }

    for (std::size_t index = 0; index < flashTrack.size(); ++index) {
      const auto& key = flashTrack.at(index);
      const int frame = number(field(key, "frame"), -1);
      const int duration = number(field(key, cells ? "flashDuration" : "duration"));
      const auto scope = cells ? flashScope(field(key, "flashScope")) : FlashScope::Target;
      const auto& color = field(key, cells ? "flashColor" : "color");
      if (frame < 0 || duration <= 0 || scope < FlashScope::Target || scope > FlashScope::Hide_Target) {
        continue;
      }

      if (scope == FlashScope::Hide_Target) {
        flashes.push_back({.frame = frame, .duration = duration, .scope = scope, .color = {}, .source = index});
      } else if (color.is_array() && color.size() >= 4) {
        const auto channel = [&](int indexInColor) {
          return static_cast<float>(std::clamp(number(color.at(indexInColor)), 0, 255)) / 255.F;
        };
        flashes.push_back({.frame = frame, .duration = duration, .scope = scope, .color = Color::rgba(channel(0), channel(1), channel(2), channel(3)), .source = index});
      }
    }

    std::ranges::stable_sort(flashes, {}, &Flash::frame);

    // MZ has a single target flash. A replacement can finish earlier than
    // the flash it supersedes. MV uses the authored cell count instead.
    if (!cells && !flashes.empty()) {
      const auto& last = flashes.back();
      lastTiming = std::max(lastTiming, last.frame + last.duration);
    }
  }

  [[nodiscard]] bool currentProject() const {
    return !project.empty() && ResourceManager::instance()->imagePath().lexically_normal() == (project / "img").lexically_normal();
  }

  void loadScene() {
    if (project.empty()) {
      return;
    }

    const auto input = rpgm::databaseInput(project / rpgm::files::projectRelative(rpgm::files::SYSTEM));
    if (!input) {
      return;
    }

    const auto& system = input->value();
    if (!cells) {
      const auto& advanced = field(system, "advanced");
      width = static_cast<float>(std::clamp(number(field(advanced, "screenWidth"), CellAnimation::WIDTH), 1, 16384));
      height = static_cast<float>(std::clamp(number(field(advanced, "screenHeight"), CellAnimation::HEIGHT), 1, 16384));
    }

    if (!currentProject()) {
      return;
    }

    auto* resources = ResourceManager::instance();
    if (!cells) {
      if (const auto name = assetName(system, "battleback1Name"); !name.empty()) {
        floor = resources->loadBattlebacks1Image(name);
      }

      if (const auto name = assetName(system, "battleback2Name"); !name.empty()) {
        wall = resources->loadBattlebacks2Image(name);
      }
    }

    if (const auto name = assetName(system, "battlerName"); !name.empty()) {
      const auto hue = number(field(system, "battlerHue"));
      enemy = field(system, "optSideView") == true ? resources->loadSVEnemyImage(name, hue) : resources->loadEnemyImage(name, hue);
    }
  }

  void open() {
    cells = animationType(record) == AnimationType::Cells;
    loadTimings();
    loadScene();
    if (cells) {
      if (!animation.load(project, record)) {
        error = tr("Check the frames and sprite sheets.");
      }

      return;
    }
#if ORE_EFFECT_SPRITES
    if (assetName(record, "effectName").empty()) {
      error = tr("No effect selected.");
      return;
    }

    if (!effect.load(project, record)) {
      error = tr("Check the effect file and settings.");
      return;
    }

    error = particles.load(effect);
#else
    error = tr("Particle preview unavailable in this build.");
#endif
  }

  [[nodiscard]] Color flashAt(int frame, FlashScope scope, const AnimationPlayback& disabled) const {
    for (const auto& flash : std::views::reverse(flashes)) {
      if (flash.scope != scope || frame < flash.frame || disabled.hiddenFlashes.contains(flash.source)) {
        continue;
      }

      auto color = flash.color;
      if (flash.scope == FlashScope::Hide_Target) {
        color.a = frame - flash.frame < flash.duration ? 1.F : 0.F;
      } else {
        color.a *= AnimationActions::flashOpacity(frame - flash.frame, flash.duration, cells);
      }

      return color;
    }

    return Color::rgba(0, 0, 0, 0);
  }

  void drawCells(render::Renderer& renderer, Rect viewport, int frame, Color base, Color placeholder, std::optional<Color> check, const AnimationPlayback& disabled) {
    if (!error.empty()) {
      return;
    }

    const float displayScale = viewport.width / width;
    if (cachedScale != displayScale || cachedCheck != check || cachedFrame != frame || base != cachedBase || placeholder != cachedTarget) {
      const CellAnimation::Target target{
          .image = enemy,
          .flash = flashAt(frame, FlashScope::Target, disabled),
          .hidden = flashAt(frame, FlashScope::Hide_Target, disabled).a > 0,
          .placeholder = placeholder,
      };
      const auto pixels = animation.render(frame, base, false, &target, disabled.hiddenCells, check, displayScale);
      cachedScale = displayScale;
      cachedCheck = check;
      cellFrame = Image::fromRGBA8(CellAnimation::WIDTH, CellAnimation::HEIGHT, pixels).withFilter(render::TextureFilter::Nearest);
      cachedFrame = frame;
      cachedBase = base;
      cachedTarget = placeholder;
    }

    if (!cellFrame.isNull()) {
      renderer.drawImage(viewport, cellFrame);
    }

    if (const auto screen = flashAt(frame, FlashScope::Screen, disabled); screen.a > 0) {
      renderer.drawRectFilled(viewport, screen);
    }
  }

  void drawEnemy(render::Renderer& renderer, Rect bounds, Color tint, const Theme& theme) {
    if (enemy.isNull()) {
      renderer.drawRect(bounds, theme.palette.surface, theme.palette.border);
      if (tint.a > 0) {
        renderer.drawRectFilled(bounds, tint);
      }

      return;
    }

    renderer.drawImage(bounds, enemy);
    if (tint.a <= 0) {
      return;
    }

    if (silhouette.isNull()) {
      const auto pixels = enemy.rgba8();
      std::vector<std::uint8_t> mask(pixels.size(), 255);
      for (std::size_t i = 3; i < pixels.size(); i += 4) {
        mask.at(i) = pixels.subspan(i, 1).front();
      }

      silhouette = Image::fromRGBA8(enemy.width(), enemy.height(), mask);
    }

    const auto color = tint.toABGR32();
    const auto corner = [color](float left, float top, float textureX, float textureY) {
      return render::Vertex2D{.position = {.x = left, .y = top}, .uv = {.x = textureX, .y = textureY}, .colorABGR = color};
    };

    renderer.drawImageQuad({{corner(bounds.x, bounds.y, 0, 0), corner(bounds.right(), bounds.y, 1, 0), corner(bounds.right(), bounds.bottom(), 1, 1), corner(bounds.x, bounds.bottom(), 0, 1)}},
                           silhouette);
  }

  bool drawEffect(render::Renderer& renderer, Rect viewport, int frame, const Theme& theme, int effectFrames, const AnimationPlayback& disabled) {
    if (!floor.isNull()) {
      renderer.drawImage(viewport, floor);
    }

    if (!wall.isNull()) {
      renderer.drawImage(viewport, wall);
    }

    const float scale = viewport.height / height;
    const float targetHeight = enemy.isNull() ? 48.F : static_cast<float>(enemy.height());
    const float targetWidth = enemy.isNull() ? 48.F : static_cast<float>(enemy.width());
    const auto center = util::rectCenter(viewport);
    drawEnemy(renderer, {.x = center.x - (scale * targetWidth / 2), .y = center.y - (scale * targetHeight / 2), .width = scale * targetWidth, .height = scale * targetHeight},
              flashAt(frame, FlashScope::Target, disabled), theme);
    if (disabled.hideEffect) {
      // Keep the measured clock and independent sound/flash tracks alive.
      // Seeking on the next visible tick catches the effect up to the playhead.
      return frame < effectFrames;
    }

#if ORE_EFFECT_SPRITES
    if (!error.empty()) {
      return false;
    }

    // The editor previews a single target. Display type controls target
    // selection in game and does not disable the preview's bottom anchor.
    const float anchorY = field(record, "alignBottom") == true ? targetHeight / 2 : 0.F;

    if (!particles.seek(frame)) {
      error = tr("Could not play the particle effect.");
      return false;
    }

    if (!particles.active()) {
      return false;
    }

    error = particles.draw(renderer, viewport, height, anchorY);
    return error.empty();

#else
    return false;
#endif
  }
};

AnimationPreview::AnimationPreview(AnimationTimeline& timeline)
: m_timeline(&timeline)
, m_tracks(timeline.playbackChanged.connectScoped([this] {
  updatePlayback();
})) {}

AnimationPreview::~AnimationPreview() = default;

void AnimationPreview::updatePlayback() {
  if (m_state == nullptr) {
    return;
  }

  m_state->cachedFrame = -1;
  m_state->audio.setMuted(m_timeline->playback().mutedSounds);
}

void AnimationPreview::clear() {
  m_state.reset();
  m_timeline->setSheets({});
  m_timeline->setEffectLifetime({});
  setToolTip({});
}

void AnimationPreview::setRecord(const fs::path& project, const Json& record) {
  if (m_state && m_state->project == project && m_state->record == record) {
    return;
  }

  m_timeline->setPlaying(false);
  m_state = std::make_unique<State>();
  m_state->project = project;
  m_state->record = record;
  m_state->open();
  if (m_state->cells) {
    m_state->collectPatterns();
  }

  updatePlayback();
  m_timeline->setSheets(m_state->animation.sheets());
  m_timeline->setEffectLifetime(effectLifetime());
  setToolTip(m_state->error);
}

bool AnimationPreview::ready() const noexcept {
  return m_state && m_state->ready();
}

EffectLifetime AnimationPreview::effectLifetime() const noexcept {
#if ORE_EFFECT_SPRITES
  if (!ready() || m_state->cells) {
    return {};
  }

  return m_state->particles.lifetime();
#else
  return {};
#endif
}

void AnimationPreview::playSounds(int first, int last) {
  if (m_state) {
    m_state->audio.play(first, last);
  }
}

void AnimationPreview::stopSounds() {
  if (m_state) {
    m_state->audio.stop();
  }
}

bool AnimationPreview::playingSounds() const {
  return m_state && m_state->audio.playing();
}

bool AnimationPreview::handle(const render::InputEvent& event, glacier::Vec2 cursor) {
  using enum render::InputEventType;
  if (!isVisible() || !ready() || !m_state->cells || m_timeline->isPlaying() || geometry().height <= 34 || geometry().width <= 12) {
    return false;
  }

  auto& state = *m_state;
  const auto area = state.layout(geometry());
  const auto& viewport = area.viewport;
  const int frame = m_timeline->frame();
  if (state.dragging >= 0 && (event.type == MouseMove || event.type == MouseUp)) {
    state.position = {.x = cursor.x + state.offset.x, .y = cursor.y + state.offset.y};
    if (event.type == MouseMove && event.leftButtonHeld.value_or(true)) {
      return true;
    }

    const int slot = std::exchange(state.dragging, -1);
    if (event.type != MouseUp || event.button != 1 || frame != state.dragFrame || !viewport.contains(cursor)) {
      return true;
    }

    const auto& data = state.record.at("frames").at(frame).at(slot);
    const auto box = state.component(viewport, frame, slot);
    const auto center = util::rectCenter(box);
    const float ratio = state.width / viewport.width;
    const int offsetX = cellOffset(data, 1) + static_cast<int>(std::round((state.position.x - center.x) * ratio));
    const int offsetY = cellOffset(data, 2) + static_cast<int>(std::round((state.position.y - center.y) * ratio));
    if (offsetX != cellOffset(data, 1) || offsetY != cellOffset(data, 2)) {
      m_timeline->placeCell(slot, number(data.at(0)), offsetX, offsetY);
    }

    return true;
  }

  const bool press = event.type == MouseDown && event.button == 1;
  if (area.strip.height > 0 && area.strip.contains(cursor) && (press || event.type == MouseWheel)) {
    const float local = cursor.x - area.strip.x;
    const int item = static_cast<int>((local - 22.F) / 36.F);
    if (event.type == MouseWheel || local < 22.F || local >= area.strip.width - 22.F) {
      const bool back = event.type == MouseWheel ? event.y > 0 : local < 22.F;
      state.first = std::clamp(state.first + (back ? -area.count : area.count), 0, std::max(0, static_cast<int>(state.patterns.size()) - area.count));
    } else if (item < area.count && state.first + item < std::ssize(state.patterns)) {
      const int pattern = state.patterns.at(state.first + item).index;
      state.brush = state.brush == pattern ? -1 : pattern;
    }

    return true;
  }

  if (!press || !viewport.contains(cursor)) {
    return false;
  }

  if (state.brush >= 0) {
    const float ratio = state.width / viewport.width;
    const CellAnimation::Target target{.image = state.enemy, .flash = {}, .hidden = false};
    const int offsetX = static_cast<int>(std::round((cursor.x - viewport.x) * ratio)) - (CellAnimation::WIDTH / 2);
    const int offsetY = static_cast<int>(std::round((cursor.y - viewport.y) * ratio)) - state.animation.anchorY(&target);
    const int slot = m_timeline->placeCell(-1, state.brush, offsetX, offsetY);
    if (slot >= 0 && m_state) {
      m_state->selected = slot;
      m_timeline->selectCell(slot);
    }

    return true;
  }

  state.selected = -1;
  for (int slot = static_cast<int>(CellAnimation::LAYER_COUNT) - 1; slot >= 0; --slot) {
    const auto box = state.component(viewport, frame, slot);
    if (box.width > 0 && box.contains(cursor)) {
      state.position = util::rectCenter(box);
      state.offset = {.x = state.position.x - cursor.x, .y = state.position.y - cursor.y};
      state.dragFrame = frame;
      state.selected = slot;
      state.dragging = slot;
      m_timeline->selectCell(slot);
      break;
    }
  }

  return true;
}

void AnimationPreview::paint(render::Renderer& renderer, const Theme& theme) {
  const auto bounds = geometry();
  if (!m_state || bounds.width <= 12 || bounds.height <= 34) {
    return;
  }

  auto& state = *m_state;
  const auto& palette = theme.palette;
  renderer.drawRect(bounds, palette.surface, palette.border, theme.metrics.cornerRadius);
  const auto area = state.layout(bounds);
  const auto& viewport = area.viewport;
  renderer.pushClipRect(viewport);
  renderer.drawRectFilled(viewport, palette.base);
  const int frame = m_timeline->frame();
  const bool editing = !m_timeline->isPlaying();
  static const AnimationPlayback noFilters;
  const auto& disabled = editing ? noFilters : m_timeline->playback();
  if (state.cells) {
    constexpr auto checker = checkerboard::shade(checkerboard::WHITE);
    state.drawCells(renderer, viewport, frame, editing ? checkerboard::shade(checkerboard::GRAY) : palette.base, palette.border, editing ? std::optional{checker} : std::nullopt, disabled);
    if (editing) {
      for (int slot = 0; std::cmp_less(slot, CellAnimation::LAYER_COUNT); ++slot) {
        auto box = state.component(viewport, frame, slot);
        if (box.width <= 0) {
          continue;
        }

        if (state.dragging == slot && state.dragFrame == frame) {
          box.x = state.position.x - (box.width / 2.F);
          box.y = state.position.y - (box.height / 2.F);
        }

        const bool selected = state.selected == slot;
        const auto ink = selected ? palette.accent : palette.border;
        const auto light = glacier::util::colorLerp(ink, Color::rgba(1, 1, 1, ink.a), 0.24F);
        const auto dark = glacier::util::colorLerp(ink, Color::rgba(0, 0, 0, ink.a), 0.32F);
        const auto number = std::to_string(slot + 1);
        const auto size = renderer.measureText(number);
        const Rect tag{.x = box.x, .y = box.y, .width = std::min(box.width, std::ceil(size.width) + 6.F), .height = std::min(box.height, std::ceil(size.height))};
        renderer.pushClipRect(tag);
        renderer.drawRectFilled(tag, palette.base);
        if (size.width > tag.width - 2.F || size.height > tag.height) {
          auto font = glacier::FontManager::current().defaultFont();
          const float fit = std::min((tag.width - 2.F) / std::max(1.F, size.width), tag.height / std::max(1.F, size.height));
          font.pointSize = std::max(1.F, std::floor(font.pointSize * fit));
          const auto scaled = renderer.measureText(number, font);
          renderer.drawText({.x = tag.x + ((tag.width - scaled.width) * .5F), .y = tag.y + ((tag.height - scaled.height) * .5F)}, number, palette.textPrimary, font);
        } else {
          renderer.drawCenteredText(tag, number, palette.textPrimary);
        }

        renderer.popClipRect();
        renderer.drawRectBorderGradient(box, light, dark, selected ? 2.F : 1.F, 1.F);
      }
    }
  } else if (!state.drawEffect(renderer, viewport, frame, theme, effectFrames(), disabled) && m_timeline->isPlaying() && frame >= state.lastTiming &&
             (state.lastTiming > 0 || !m_timeline->looping() || !state.audio.playing())) {
    // With just one frame-zero cue, let it finish before the next loop.
    m_timeline->finishPlayback();
  }

  renderer.popClipRect();
  if (state.cells) {
    state.drawStrip(renderer, area, theme);
  }

  if (!state.cells) {
    m_timeline->setEffectLifetime(effectLifetime());
  }

#if ORE_EFFECT_SPRITES
  if (!state.reported && !state.error.empty() && !state.effect.file.empty()) {
    std::clog << state.effect.name << " — " << state.error << '\n';
    state.reported = true;
  }
#endif

  if (toolTip() != state.error) {
    setToolTip(state.error);
  }

  const Rect header{.x = bounds.x + 5, .y = bounds.y + 3, .width = bounds.width - 10, .height = 20};
  const auto title = state.cells && !m_timeline->isPlaying() ? tr("Frame editor") : tr("Preview");
  const auto caption = state.error.empty() ? title : state.error;
  renderer.pushClipRect(header);
  renderer.drawCenteredText(header, renderer.measureText(caption).width <= header.width ? caption : tr("Preview unavailable"), state.error.empty() ? palette.textPrimary : palette.warning);
  renderer.popClipRect();
}
} // namespace editor
