#include "Editor/Graphics/CheckeredCompositeTexture.hpp"

#include "Editor/App/Application.hpp"

// static int roundUp(const int numToRound, const int multiple) {
//   if (multiple == 0)
//     return numToRound;
//
//   int remainder = abs(numToRound) % multiple;
//   if (remainder == 0)
//     return numToRound;
//
//   if (numToRound < 0)
//     return -(abs(numToRound) - remainder);
//   return numToRound + multiple - remainder;
// }

CheckeredCompositeTexture::CheckeredCompositeTexture()
: m_checker(32, 32) {}

ImTextureID CheckeredCompositeTexture::get() {
  if (m_isDirty) {
    update();
  }

  return m_compositedTexture ? reinterpret_cast<ImTextureID>(m_compositedTexture->textureId()) : ImTextureID_Invalid;
}

void CheckeredCompositeTexture::setSize(const int finalWidth, const int finalHeight) {
  const auto tmp = Point(finalWidth, finalHeight);
  if (tmp == m_finalSize) {
    return;
  }
  m_finalSize = tmp;
  m_isDirty = true;
}

void CheckeredCompositeTexture::setTexturesToComposite(const std::vector<CompositeTexture>& texturesToComposite) {
  m_texturesToComposite = texturesToComposite;
  m_isDirty = true;
}

void CheckeredCompositeTexture::update() {
  if (m_finalSize.isNull() || !m_isDirty) {
    return;
  }

  if (!m_compositedTexture) {
    m_compositedTexture = std::make_unique<GpuTexture>(*App::APP->getRenderer(), m_finalSize.x(), m_finalSize.y(), GpuTexture::Format::RGBA8, true);
  }
  const int cols = std::ceil(static_cast<float>(m_finalSize.x()) / static_cast<float>(m_checker.width()));
  const int rows = std::ceil(static_cast<float>(m_finalSize.y()) / static_cast<float>(m_checker.height()));

  auto* renderer = App::APP->getRenderer();
  renderer->beginTarget(*m_compositedTexture);
  renderer->clear();

  if (const GpuTexture* checker = m_checker.gpuTexture()) {
    const RectF screct{0, 0, static_cast<float>(m_checker.width()), static_cast<float>(m_checker.height())};
    for (int i = 0; i <= rows; ++i) {
      for (int j = 0; j <= cols; ++j) {
        const RectF dstrect{static_cast<float>(j * m_checker.width()), static_cast<float>(i * m_checker.height()), static_cast<float>(m_checker.width()), static_cast<float>(m_checker.height())};
        renderer->drawTexture(*checker, screct, dstrect);
      }
    }
  }

  for (const auto& [texture, originalSize, offset, scaleToRect] : m_texturesToComposite) {
    const float aspect = static_cast<float>(originalSize.x()) / static_cast<float>(originalSize.y());
    int width = originalSize.x();
    int height = originalSize.y();

    if (scaleToRect) {
      width = m_finalSize.x();
      height = static_cast<int>(static_cast<float>(m_finalSize.x()) / aspect);
      if (height > m_finalSize.y()) {
        height = m_finalSize.y();
        width = static_cast<int>(static_cast<float>(m_finalSize.y()) * aspect);
      }
    }

    const RectF screct = {
        static_cast<float>(offset.x()),
        static_cast<float>(offset.y()),
        static_cast<float>(originalSize.x()),
        static_cast<float>(originalSize.y()),
    };
    const RectF dstrect = {
        std::abs(static_cast<float>(m_finalSize.x() / 2 - (width / 2))) + 1,
        std::abs(static_cast<float>(m_finalSize.y() / 2 - (height / 2))) + 1,
        static_cast<float>(width - 2),
        static_cast<float>(height - 2),
    };
    if (texture.gpuTexture()) {
      renderer->drawTexture(*texture.gpuTexture(), screct, dstrect);
    }
  }

  renderer->endTarget();
  m_isDirty = false;
}
