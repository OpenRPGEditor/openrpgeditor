#include "Editor/Graphics/EffectPreview.hpp"
#include "Editor/Graphics/EffectAnimation.hpp"
#include "Editor/Map/PreviewClock.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/Renderer.hpp"
#include <EffekseerRendererGL.h>

#include <chrono>
#include <iostream>
#include <thread>

namespace editor {
namespace {
using namespace glacier;

class Player {
  EffekseerRendererGL::RendererRef m_renderer;
  Effekseer::ManagerRef m_manager;
  Effekseer::EffectRef m_effect;
  Effekseer::Handle m_handle = -1;
  int m_frame = 0;
  EffectAnimation m_animation;

public:
  bool open(const EffectAnimation& animation) {
    m_animation = animation;
    m_renderer = EffekseerRendererGL::Renderer::Create(4096, EffekseerRendererGL::OpenGLDeviceType::OpenGL3);
    m_manager = Effekseer::Manager::Create(4096);
    if (!m_renderer || !m_manager)
      return false;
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
    return m_effect && restart();
  }

  bool restart() {
    if (m_handle >= 0) {
      m_manager->StopEffect(m_handle);
      m_manager->Update();
    }
    m_handle = m_manager->Play(m_effect, 0, 0, 0);
    if (m_handle < 0)
      return false;
    m_manager->SetRotation(m_handle, m_animation.x, m_animation.y, m_animation.z);
    const float scale = m_animation.scale;
    m_manager->SetScale(m_handle, scale, scale, scale);
    m_manager->SetSpeed(m_handle, m_animation.speed);
    m_frame = 0;
    m_manager->Update(0.f);
    return true;
  }

  bool step(bool loop) {
    if (loop && !m_manager->Exists(m_handle))
      return restart();
    m_manager->Update();
    ++m_frame;
    return true;
  }

  bool draw(const render::DisplayMetrics& metrics) {
    const auto width = static_cast<int>(metrics.pixelWidth);
    const auto height = static_cast<int>(metrics.pixelHeight);
    if (!width || !height)
      return true;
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
    if (started)
      m_manager->Draw();
    const bool success = started && m_renderer->EndRendering();
    glViewport(0, 0, width, height);
    return success;
  }
};
} // namespace

bool previewEffect(render::Renderer& renderer, const Theme& theme, const std::filesystem::path& project, int id, int captureFrame) {
  EffectAnimation animation;
  if (!animation.load(project, id)) {
    std::cerr << trFormat("Could not find MZ effect for animation {}.", id) << '\n';
    return false;
  }
  auto& window = renderer.window();
  if (renderer.device().backendType() != render::BackendType::OpenGL || !window.isOpen())
    return false;
  window.setTitle(trFormat("OpenRPGEditor — {} — Space to pause, Enter to replay", animation.name));
  Player player;
  if (!player.open(animation)) {
    std::cerr << trFormat("Could not start effect {}.", animation.name) << '\n';
    return false;
  }
  for (int i = 0; i < captureFrame; ++i)
    if (!player.step(false))
      return false;
  bool paused = false;
  PreviewClock clock;
  while (window.isOpen()) {
    render::InputEvent event{};
    while (window.pollEvent(event)) {
      if (event.type == render::InputEventType::KeyEscape)
        return true;
      if (event.type == render::InputEventType::KeyEnter && !player.restart())
        return false;
      if (event.type == render::InputEventType::KeySpace)
        paused = !paused;
    }
    if (!window.isOpen())
      break;
    bool valid = true;
    if (captureFrame < 0)
      clock.advance(PreviewClock::Clock::now(), [&] {
        if (!paused && valid)
          valid = player.step(true);
      });
    if (!valid)
      return false;
    window.beginPass(theme.palette.windowBg);
    window.endPass();
    if (!player.draw(window.displayMetrics()))
      return false;
    if (captureFrame >= 0)
      return true;
    window.present();
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
  }
  return captureFrame < 0;
}
} // namespace editor
