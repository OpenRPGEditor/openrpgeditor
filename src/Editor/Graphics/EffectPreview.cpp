#include "Editor/Graphics/EffectPreview.hpp"
#include "Editor/Graphics/CellAnimation.hpp"
#include "Editor/Graphics/EffectAnimation.hpp"
#include "Editor/Map/PreviewClock.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/Renderer.hpp"
#if ORE_EFFECT_SPRITES
#include "Editor/Graphics/EffectSpriteRenderer.hpp"
#endif
#if ORE_EFFECT_PREVIEW
#include <EffekseerRendererGL.h>
#endif

#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

namespace editor {
namespace {

class CellPlayer {
  int m_tick = 0;
  int m_cached = -1;
  glacier::Image m_frame;

public:
  CellAnimation animation;

  bool restart() {
    m_tick = 0;
    return true;
  }

  bool step(bool loop) {
    ++m_tick;
    if (loop && m_tick == animation.frameCount() * CellAnimation::TICKS_PER_FRAME) {
      restart();
    }

    return true;
  }

  bool draw(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    const int index = m_tick / CellAnimation::TICKS_PER_FRAME;
    if (index != m_cached) {
      const auto pixels = animation.render(index, theme.palette.windowBg);
      m_frame = glacier::Image::fromRGBA8(CellAnimation::WIDTH, CellAnimation::HEIGHT, pixels).withFilter(glacier::render::TextureFilter::Nearest);
      m_cached = index;
    }

    const auto& metrics = renderer.window().displayMetrics();
    const float width = metrics.logicalViewportWidth();
    const float height = metrics.logicalViewportHeight();
    const float scale = glacier::util::min(width / CellAnimation::WIDTH, height / CellAnimation::HEIGHT);
    const float w = CellAnimation::WIDTH * scale;
    const float h = CellAnimation::HEIGHT * scale;
    renderer.beginFrame(theme);
    if (!m_frame.isNull()) {
      renderer.drawImage({(width - w) / 2, (height - h) / 2, w, h}, m_frame);
    }

    renderer.endFrame(false);
    return true;
  }
};

#if ORE_EFFECT_PREVIEW || ORE_EFFECT_SPRITES
class EffectPlayer {
#if ORE_EFFECT_PREVIEW
  EffekseerRendererGL::RendererRef m_renderer;
#endif
#if ORE_EFFECT_SPRITES
  std::unique_ptr<EffectSpriteRenderer> m_sprites;
#endif
  Effekseer::ManagerRef m_manager;
  Effekseer::EffectRef m_effect;
  Effekseer::Handle m_handle = -1;
  int m_frame = 0;
  EffectAnimation m_animation;

public:
  bool open(const EffectAnimation& animation, bool sprites) {
    m_animation = animation;
    m_manager = Effekseer::Manager::Create(4096);
    if (!m_manager) {
      return false;
    }

    if (sprites) {
#if ORE_EFFECT_SPRITES
      m_sprites = std::make_unique<EffectSpriteRenderer>(*m_manager.Get());
      m_effect = Effekseer::Effect::Create(m_manager, animation.file.u16string().c_str());
      if (!m_sprites->load(m_effect, animation.file)) {
        std::cerr << m_sprites->error() << '\n';
        return false;
      }
#else
      std::cerr << tr("This build lacks EffekseerRendererCommon.") << '\n';
      return false;
#endif
    } else {
#if ORE_EFFECT_PREVIEW
      m_renderer = EffekseerRendererGL::Renderer::Create(4096, EffekseerRendererGL::OpenGLDeviceType::OpenGL3);
      if (!m_renderer) {
        return false;
      }

      m_renderer->SetRestorationOfStatesFlag(true);
      m_manager->SetSpriteRenderer(m_renderer->CreateSpriteRenderer());
      m_manager->SetRibbonRenderer(m_renderer->CreateRibbonRenderer());
      m_manager->SetRingRenderer(m_renderer->CreateRingRenderer());
      m_manager->SetTrackRenderer(m_renderer->CreateTrackRenderer());
      m_manager->SetModelRenderer(m_renderer->CreateModelRenderer());
      m_manager->SetTextureLoader(m_renderer->CreateTextureLoader());
      m_manager->SetModelLoader(m_renderer->CreateModelLoader());
      m_manager->SetMaterialLoader(m_renderer->CreateMaterialLoader());
      m_effect = Effekseer::Effect::Create(m_manager, animation.file.u16string().c_str());
#else
      return false;
#endif
    }

    return m_effect && restart();
  }

  bool restart() {
    if (m_handle >= 0) {
      m_manager->StopEffect(m_handle);
      m_manager->Update();
    }

    m_handle = m_manager->Play(m_effect, 0, 0, 0);
    if (m_handle < 0) {
      return false;
    }

    m_manager->SetRotation(m_handle, m_animation.x, m_animation.y, m_animation.z);
    const float scale = m_animation.scale;
    m_manager->SetScale(m_handle, scale, scale, scale);
    m_manager->SetSpeed(m_handle, m_animation.speed);
    m_frame = 0;
    m_manager->Update(0.f);
    return true;
  }

  bool step(bool loop) {
    if (loop && !m_manager->Exists(m_handle)) {
      return restart();
    }

    m_manager->Update();
    ++m_frame;
    return true;
  }

  bool draw(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
    auto& window = renderer.window();
    bool drawn = false;
#if ORE_EFFECT_SPRITES
    if (m_sprites) {
      window.schedule({glacier::render::RenderStage::Background, [&](auto& target, auto&) {
                         drawn = m_sprites->draw(target, *m_manager.Get(), m_animation);
                         if (!drawn) {
                           std::cerr << m_sprites->error() << '\n';
                         }
                       }});
    }
#endif
#if ORE_EFFECT_PREVIEW
    if (m_renderer) {
      // The GL window submits Glacier's clear at endPass. Draw afterwards,
      // before presenting, so the native renderer keeps the complete effect.
      window.schedule({glacier::render::RenderStage::AfterFrame, [&](auto&, auto& target) {
                         drawn = drawGL(target);
                       }});
    }
#endif
    renderer.beginFrame(theme);
    renderer.endFrame(false);
    return drawn;
  }
#if ORE_EFFECT_PREVIEW
private:
  bool drawGL(glacier::render::RenderWindow& window) {
    const auto& metrics = window.displayMetrics();
    const auto width = static_cast<int>(metrics.pixelWidth);
    const auto height = static_cast<int>(metrics.pixelHeight);
    if (!width || !height) {
      return true;
    }

    // MZ projects each effect into a fixed square viewport centred on its target.
    constexpr int side = 4096;
    Effekseer::Matrix44 projection;
    projection.Indentity();
    projection.Values[1][1] = -1;
    projection.Values[2][3] = -static_cast<float>(side) / height;
    Effekseer::Matrix44 camera;
    camera.Translation(0, 0, -10);
    m_renderer->SetProjectionMatrix(projection);
    m_renderer->SetCameraMatrix(camera);
    m_renderer->SetTime(m_frame / 60.f);
    glDisable(GL_SCISSOR_TEST);
    // Glacier clears the color attachment. MZ effects also use depth testing.
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glViewport((width - side) / 2 + m_animation.offsetX, (height - side) / 2 + m_animation.offsetY, side, side);
    const bool started = m_renderer->BeginRendering();
    if (started) {
      m_manager->Draw();
    }

    const bool success = started && m_renderer->EndRendering();
    glViewport(0, 0, width, height);
    return success;
  }
#endif
};
#endif

template <typename Player>
bool play(glacier::render::Renderer& renderer, const glacier::Theme& theme, Player& player, int captureFrame) {
  auto& window = renderer.window();
  for (int i = 0; i < captureFrame; ++i) {
    if (!player.step(false)) {
      return false;
    }
  }

  bool paused = false;
  PreviewClock clock;
  while (window.isOpen()) {
    glacier::render::InputEvent event{};
    while (window.pollEvent(event)) {
      if (event.type == glacier::render::InputEventType::KeyEscape) {
        return true;
      }

      if (event.type == glacier::render::InputEventType::KeyEnter && !player.restart()) {
        return false;
      }

      if (event.type == glacier::render::InputEventType::KeySpace) {
        paused = !paused;
      }
    }

    if (!window.isOpen()) {
      break;
    }

    bool valid = true;
    if (captureFrame < 0) {
      clock.advance(PreviewClock::Clock::now(), [&] {
        if (!paused && valid) {
          valid = player.step(true);
        }
      });
    }

    if (!valid) {
      return false;
    }

    if (!player.draw(renderer, theme)) {
      return false;
    }

    if (captureFrame >= 0) {
      return true;
    }

    window.present();
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
  }

  return captureFrame < 0;
}
} // namespace

bool previewEffect(glacier::render::Renderer& renderer, const glacier::Theme& theme, const std::filesystem::path& project, const nlohmann::ordered_json& record, int captureFrame, bool spritePreview) {
  auto& window = renderer.window();
  if (!window.isOpen()) {
    return false;
  }

  if (animationType(record) == AnimationType::Cells) {
    CellPlayer player;
    if (!player.animation.load(project, record)) {
      std::cerr << glacier::tr("Could not load animation cells or sprite sheets.") << '\n';
      return false;
    }

    const auto name = record.find("name");
    const auto title = name != record.end() && name->is_string() ? name->get<std::string>() : glacier::tr("Cell animation");
    window.setTitle(glacier::trFormat("OpenRPGEditor — {} — Space to pause, Enter to replay", title));
    return play(renderer, theme, player, captureFrame);
  }
#if ORE_EFFECT_PREVIEW || ORE_EFFECT_SPRITES
#if !ORE_EFFECT_PREVIEW
  spritePreview = true;
#endif
  EffectAnimation animation;
  if (!animation.load(project, record)) {
    std::cerr << glacier::tr("Could not find the selected MZ effect.") << '\n';
    return false;
  }

  window.setTitle(glacier::trFormat("OpenRPGEditor — {} — Space to pause, Enter to replay", animation.name));
  EffectPlayer player;
  if (!player.open(animation, spritePreview || renderer.device().backendType() != glacier::render::BackendType::OpenGL)) {
    std::cerr << glacier::trFormat("Could not start effect {}.", animation.name) << '\n';
    return false;
  }

  return play(renderer, theme, player, captureFrame);
#else
  std::cerr << tr("This build does not include the MZ effect preview.") << '\n';
  return false;
#endif
}
} // namespace editor
