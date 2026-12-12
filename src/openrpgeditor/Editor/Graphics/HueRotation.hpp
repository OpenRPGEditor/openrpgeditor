#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

/**
 * Rotates the hue of RGBA8 pixels by @p hue degrees, as RPG Maker tints an enemy's battler: each pixel's hue is turned
 * in HSL, keeping its saturation, lightness and alpha. Gray pixels stay as they are.
 */
void rotateHue(std::span<std::uint8_t> rgba, int hue);
