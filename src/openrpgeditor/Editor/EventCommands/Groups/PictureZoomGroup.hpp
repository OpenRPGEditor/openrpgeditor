#pragma once

/**
 * The Scale group of Show Picture and Move Picture, the picture's width and height in percent. Modelled on the MV
 * editor's Group_PictureZoom.
 */
class PictureZoomGroup {
public:
  void setup(const int width, const int height) {
    m_width = width;
    m_height = height;
  }

  [[nodiscard]] int width() const { return m_width; }
  [[nodiscard]] int height() const { return m_height; }

  void draw();

private:
  int m_width{100};
  int m_height{100};
};
