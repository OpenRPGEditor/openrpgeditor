#pragma once

#include <functional>
#include <string>
#include <vector>

/**
 * Where a troop's enemies are, and what it's called after them, as RPG Maker's editors work them out. Enemies are
 * placed by the middle of their image's bottom edge, on the game's screen.
 */
namespace TroopLayout {

// The game's screen, which troops are laid out on
constexpr int SCREEN_WIDTH = 816;
constexpr int SCREEN_HEIGHT = 624;
// Where the enemies stand when they're lined up
constexpr int BASELINE = 436;
// The most enemies a troop can have
constexpr int MAX_MEMBERS = 8;

/**
 * The troop's name from its enemies' names, in the order they first appear, with how many there are of those there's
 * more than one of: "Bat*2, Slime". Enemies with no name are left out.
 */
std::string autoName(const std::vector<int>& enemyIds, const std::function<std::string(int)>& nameOf);

/**
 * The x of each enemy, by the width of its image, lined up across the screen with as much room between them as at
 * either end. Enemies wider together than the screen overlap evenly instead.
 */
std::vector<int> alignedX(const std::vector<int>& widths, int screenWidth = SCREEN_WIDTH);

} // namespace TroopLayout
