#pragma once

/**
 * The Blend group of Show Picture and Move Picture, the picture's opacity and blend mode. Modelled on the MV editor's
 * Group_PictureBlend.
 */
class PictureBlendGroup {
public:
  void setup(const int opacity, const int blendMode) {
    m_opacity = opacity;
    m_blendMode = blendMode;
  }

  [[nodiscard]] int opacity() const { return m_opacity; }
  [[nodiscard]] int blendMode() const { return m_blendMode; }

  void draw();

private:
  int m_opacity{255};
  int m_blendMode{0};
};
