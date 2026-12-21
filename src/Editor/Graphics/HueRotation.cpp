#include "Editor/Graphics/HueRotation.hpp"

#include <algorithm>
#include <cmath>

void rotateHue(const std::span<std::uint8_t> rgba, const int hue) {
  const int offset = ((hue % 360) + 360) % 360;
  if (offset == 0) {
    return;
  }

  for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
    const double r = rgba[i];
    const double g = rgba[i + 1];
    const double b = rgba[i + 2];
    const double min = std::min({r, g, b});
    const double max = std::max({r, g, b});
    const double delta = max - min;
    if (delta <= 0.) {
      continue; // Gray has no hue to turn
    }

    // To HSL, with the lightness and chroma on 0-255
    double h;
    if (r == max) {
      h = 60. * std::fmod((g - b) / delta + 6., 6.);
    } else if (g == max) {
      h = 60. * ((b - r) / delta + 2.);
    } else {
      h = 60. * ((r - g) / delta + 4.);
    }

    const double l = (min + max) / 2.;
    const double s = delta / (255. - std::abs(2. * l - 255.));

    // Turned, and back
    h = std::fmod(h + offset, 360.);
    const double c = (255. - std::abs(2. * l - 255.)) * s;
    const double x = c * (1. - std::abs(std::fmod(h / 60., 2.) - 1.));
    const double m = l - c / 2.;
    double cr = m;
    double cg = m;
    double cb = m;
    if (h < 60.) {
      cr += c;
      cg += x;
    } else if (h < 120.) {
      cr += x;
      cg += c;
    } else if (h < 180.) {
      cg += c;
      cb += x;
    } else if (h < 240.) {
      cg += x;
      cb += c;
    } else if (h < 300.) {
      cr += x;
      cb += c;
    } else {
      cr += c;
      cb += x;
    }

    rgba[i] = static_cast<std::uint8_t>(std::clamp(std::round(cr), 0., 255.));
    rgba[i + 1] = static_cast<std::uint8_t>(std::clamp(std::round(cg), 0., 255.));
    rgba[i + 2] = static_cast<std::uint8_t>(std::clamp(std::round(cb), 0., 255.));
  }
}
