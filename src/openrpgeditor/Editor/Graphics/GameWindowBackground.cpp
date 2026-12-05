#include "Editor/Graphics/GameWindowBackground.hpp"

#include "Editor/Application.hpp"

#include <algorithm>

void GameWindowBackground::update(const int r, const int g, const int b) {
  if (!ResourceManager::instance()) {
    return;
  }

  auto* renderer = App::APP->getWindow()->getRenderer();
  if (!m_renderTexture) {
    m_renderTexture = renderer->createTexture(m_width, m_height, Renderer::PixelFormat::RGBA8, true);
  }

  if (!m_resultTexture) {
    m_resultTexture = renderer->createTexture(m_width, m_height, Renderer::PixelFormat::RGBA8, true);
  }

  if (!m_windowTexture) {
    m_windowTexture = ResourceManager::instance()->loadSystemImage("Window");
  }

  if (!m_renderTexture || !m_resultTexture || !m_windowTexture) {
    return;
  }

  auto* renderTexture = static_cast<SDL_GPUTexture*>(m_renderTexture);
  auto* windowTexture = static_cast<SDL_GPUTexture*>(m_windowTexture.get());
  const RectF bounds(0, 0, m_width, m_height);
  if (m_sizeChanged || !m_isInitialized) {
    renderer->beginTarget(renderTexture);
    renderer->clear();
    renderer->drawTexture(windowTexture, RectF(0, 0, 96, 96), bounds);
    renderer->drawTextureTiled(windowTexture, RectF(0, 96, 96, 96), bounds);
    renderer->endTarget();
    m_sizeChanged = false;
    m_isInitialized = true;
  }

  // Copy the background over, then shift each color channel by the tone, leaving alpha alone. The GPU clamps the
  // result to [0, 255] for us, so positive and negative components are applied as separate add and subtract passes.
  const auto oldBlendState = renderer->blendState();
  renderer->beginTarget(static_cast<SDL_GPUTexture*>(m_resultTexture));
  renderer->setBlendState(Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ZERO));
  renderer->drawTexture(renderTexture, bounds, bounds);

  auto toneBlend = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE);
  toneBlend.enable_color_write_mask = true;
  toneBlend.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
  renderer->setBlendState(toneBlend);
  renderer->fillRect(bounds, Color(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255)));

  toneBlend.color_blend_op = SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
  renderer->setBlendState(toneBlend);
  renderer->fillRect(bounds, Color(std::clamp(-r, 0, 255), std::clamp(-g, 0, 255), std::clamp(-b, 0, 255)));

  renderer->endTarget();
  renderer->setBlendState(oldBlendState);
}

void GameWindowBackground::setSize(const int width, const int height) {
  if (width != m_width || height != m_height) {
    App::APP->getWindow()->getRenderer()->releaseTexture(static_cast<SDL_GPUTexture*>(m_resultTexture));
    App::APP->getWindow()->getRenderer()->releaseTexture(static_cast<SDL_GPUTexture*>(m_renderTexture));
    m_resultTexture = nullptr;
    m_renderTexture = nullptr;
    m_width = width;
    m_height = height;
    m_sizeChanged = true;
  }
}