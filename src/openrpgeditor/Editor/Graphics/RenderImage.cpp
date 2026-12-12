#include "Editor/Graphics/RenderImage.hpp"

#include "Editor/App/Application.hpp"
#include "Editor/Graphics/Texture.hpp"
#include "Editor/App/Log.hpp"

void RenderImage::createTexture() { m_renderImage[m_workBuffer] = std::make_unique<GpuTexture>(*App::APP->getRenderer(), m_pendingWidth, m_pendingHeight, GpuTexture::Format::RGBA8, true); }

RenderImage::RenderImage(const int width, const int height, const bool doubleBuffered)
: m_pendingWidth(width)
, m_pendingHeight(height)
, m_doubleBuffered(doubleBuffered) {
  for (int i = 0; i < 2; ++i) {
    m_width[i] = width;
    m_height[i] = height;
  }

  if (!m_doubleBuffered) {
    m_workBuffer = m_currentBuffer = 0;
  }
}

RenderImage::~RenderImage() = default;

void RenderImage::setSize(int width, int height) {
  m_pendingWidth = width;
  m_pendingHeight = height;
  m_bufferInvalid[0] = true;
  m_bufferInvalid[1] = true;
}

void RenderImage::setCurrentCompositionMode() const {
  SDL_GPUColorTargetBlendState blendState{};
  switch (m_compositionMode) {
  case CompositionMode::SourceOver:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA);
    break;
  case CompositionMode::DestinationOver:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_GPU_BLENDFACTOR_ONE);
    break;
  case CompositionMode::Clear:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ZERO);
    break;
  case CompositionMode::Source:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ZERO);
    break;
  case CompositionMode::Destination:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE);
    break;
  case CompositionMode::SourceIn:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_DST_ALPHA, SDL_GPU_BLENDFACTOR_ZERO);
    break;
  case CompositionMode::DestinationIn:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_SRC_ALPHA);
    break;
  case CompositionMode::SourceOut:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_GPU_BLENDFACTOR_ZERO);
    break;
  case CompositionMode::DestinationOut:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ZERO, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA);
    break;
  case CompositionMode::SourceAtop:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_DST_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA);
    break;
  case CompositionMode::DestinationAtop:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_GPU_BLENDFACTOR_SRC_ALPHA);
    break;
  case CompositionMode::Xor:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA);
    break;
  case CompositionMode::Plus:
    blendState = Renderer::customBlend(SDL_GPU_BLENDFACTOR_ONE, SDL_GPU_BLENDFACTOR_ONE);
    break;
  }

  App::APP->getRenderer()->setBlendState(blendState);
}

bool RenderImage::lock() {
  if (m_locked) {
    APP_WARN("Trying to lock an already locked image");
    return false;
  }

  // First we attempt to create the texture
  if (m_bufferInvalid[m_workBuffer]) {
    createTexture();
    m_width[m_workBuffer] = m_pendingWidth;
    m_height[m_workBuffer] = m_pendingHeight;
    m_bufferInvalid[m_workBuffer] = false;
  }

  // If we don't succeed bail so we don't do anything weird
  if (!m_renderImage[m_workBuffer] || !m_renderImage[m_workBuffer]->isValid()) {
    return false;
  }

  auto* renderer = App::APP->getRenderer();
  m_locked = true;
  m_oldBlendState = renderer->blendState();
  renderer->beginTarget(*m_renderImage[m_workBuffer]);
  return true;
}

void RenderImage::unlock() {
  if (!m_locked) {
    APP_WARN("Trying to unlocked an already unlocked image");
    return;
  }

  auto* renderer = App::APP->getRenderer();
  if (renderer->currentTarget() != m_renderImage[m_workBuffer].get()) {
    APP_ERROR("RenderImage::unlock() called when on non-matching render target!");
    return;
  }

  m_renderImage[m_workBuffer]->setFilter(m_filterMode == FilterMode::Nearest ? GpuTexture::Filter::Nearest : GpuTexture::Filter::Linear);
  renderer->endTarget();
  renderer->setBlendState(m_oldBlendState);
  m_locked = false;
  std::swap(m_currentBuffer, m_workBuffer);
}

void RenderImage::eraseRect(const RectF& rect) const {
  if (!m_locked) {
    APP_WARN("Trying to erase on an unlocked image");
    return;
  }
  setCurrentCompositionMode();
  App::APP->getRenderer()->fillRect(rect, Color(0, 0, 0, 0));
}

void RenderImage::fillRect(const RectF& rect, const Color& color) const {
  if (!m_locked) {
    APP_WARN("Trying to erase on an unlocked image");
    return;
  }
  auto* renderer = App::APP->getRenderer();

  if (renderer->currentTarget() != m_renderImage[m_workBuffer].get()) {
    APP_ERROR("RenderImage::fillRect() called when on non-matching render target!");
    return;
  }
  setCurrentCompositionMode();
  renderer->fillRect(rect, color);
}

void RenderImage::drawImage(const RectF& target, const Texture& image, const Rect& src) const {
  if (image.gpuTexture()) {
    drawImage(target, *image.gpuTexture(), src);
  }
}

void RenderImage::drawImage(const RectF& target, const GpuTexture& image, const Rect& src) const {
  if (!m_locked) {
    APP_WARN("Trying to draw on an unlocked image");
    return;
  }
  auto* renderer = App::APP->getRenderer();

  if (renderer->currentTarget() != m_renderImage[m_workBuffer].get()) {
    APP_ERROR("RenderImage::drawImage() called when on non-matching render target!");
    return;
  }
  // Images have always been drawn with plain alpha blending, the composition mode only applies to fills
  renderer->setBlendState(Renderer::alphaBlend());
  const RectF source(src.x(), src.y(), src.width(), src.height());
  renderer->drawTexture(image, source, target);
}
