// The editor supplies the dialog. This plugin only builds the bottom layer.
// All work belongs to a single request so a seed can be replayed independently.
#ifdef ORE_EDITOR
class DungeonPlugin : EditorPlugin {}
#endif

const int BACKGROUND = 1536;

int smaller(int left, int right) {
  return left < right ? left : right;
}

int larger(int left, int right) {
  return left > right ? left : right;
}

class Dungeon {
  private int m_width;
  private int m_roof;
  private int m_floor;
  private int m_passage;
  private uint m_random;
  private array<int>@ m_tiles;

  // Xorshift32. Use the high bits even for small choices such as a coin toss.
  private int choose(int count) {
    m_random ^= m_random << 13;
    m_random ^= m_random >> 17;
    m_random ^= m_random << 5;
    return int((m_random >> 8) % uint(count));
  }

  // Room edges leave a roof along the sides and space for a two-tile wall
  // above. Overlapping passages never cover floor that was already carved.
  private void carve(int startX, int startY, int width, int height) {
    for (int row = startY - 3; row <= startY + height; ++row) {
      int start = row * m_width + startX;

      for (int tile = start - 1; tile <= start + width; ++tile) {
        if (row >= startY && row < startY + height && tile >= start && tile < start + width) {
          m_tiles[tile] = m_floor;
        } else if (m_tiles[tile] == BACKGROUND) {
          m_tiles[tile] = m_roof;
        }
      }
    }
  }

  // Each partition returns a doorway inside one of its rooms. Connecting the
  // two child doorways joins every room without searching for a path.
  private int rooms(int startX, int startY, int width, int height) {
    int minimum = m_passage + 3;
    int gapX = m_passage + 2;
    int gapY = m_passage + 6;
    bool splitX = width >= 2 * minimum + gapX;
    bool splitY = height >= 2 * minimum + gapY;

    if (!splitX && !splitY) {
      int roomWidth = smaller(width, minimum + choose(larger(1, width - minimum + 1)));
      int roomHeight = smaller(height, minimum + choose(larger(1, height - minimum + 1)));
      startX += choose(width - roomWidth + 1);
      startY += choose(height - roomHeight + 1);
      carve(startX, startY, roomWidth, roomHeight);
      return (startY + choose(roomHeight - m_passage + 1)) * m_width + startX + choose(roomWidth - m_passage + 1);
    }

    int firstDoor;
    int secondDoor;

    if (splitX && (!splitY || width + choose(5) >= height + 2)) {
      int left = minimum + choose(width - gapX - 2 * minimum + 1);
      firstDoor = rooms(startX, startY, left, height);
      secondDoor = rooms(startX + left + gapX, startY, width - left - gapX, height);
      int bend = startX + left + 1;
      int top = smaller(firstDoor / m_width, secondDoor / m_width);
      int bottom = larger(firstDoor / m_width, secondDoor / m_width);
      carve(firstDoor % m_width, firstDoor / m_width, bend - firstDoor % m_width + m_passage, m_passage);
      carve(bend, top, m_passage, bottom - top + m_passage);
      carve(bend, secondDoor / m_width, secondDoor % m_width - bend + m_passage, m_passage);
    } else {
      int upper = minimum + choose(height - gapY - 2 * minimum + 1);
      firstDoor = rooms(startX, startY, width, upper);
      secondDoor = rooms(startX, startY + upper + gapY, width, height - upper - gapY);
      int bend = startY + upper + 3;
      int left = smaller(firstDoor % m_width, secondDoor % m_width);
      int right = larger(firstDoor % m_width, secondDoor % m_width);
      carve(firstDoor % m_width, firstDoor / m_width, m_passage, bend - firstDoor / m_width + m_passage);
      carve(left, bend, right - left + m_passage, m_passage);
      carve(secondDoor % m_width, bend, m_passage, secondDoor / m_width - bend + m_passage);
    }

    return choose(2) == 0 ? firstDoor : secondDoor;
  }

  // Sidewinder maze. Each run has exactly one link to the previous row.
  // A horizontal divider needs three tiles for a roof and two wall faces.
  private void maze(int width, int height, int availableWidth, int availableHeight) {
    int columnStep = m_passage + 1;
    int rowStep = m_passage + 3;
    int columns = (availableWidth - 1) / columnStep;
    int rows = (availableHeight - 1) / rowStep;
    int startX = (width - columns * columnStep - 1) / 2 + 1;
    int startY = (height - rows * rowStep - 1) / 2 + 3;

    for (int row = 0; row < rows; ++row) {
      int first = 0;

      for (int column = 0; column < columns; ++column) {
        if (column + 1 < columns && (row == 0 || choose(2) == 0)) {
          continue;
        }

        carve(startX + first * columnStep, startY, (column - first) * columnStep + m_passage, m_passage);

        if (row > 0) {
          int link = first + choose(column - first + 1);
          carve(startX + link * columnStep, startY - 3, m_passage, 3);
        }

        first = column + 1;
      }

      startY += rowStep;
    }
  }

  array<int>@ generate(int width, int height, bool useMaze, bool margins, bool wide,
                       int roofTile, int wallTile, int floorTile, uint seed) {
    m_width = width;
    m_roof = roofTile;
    m_floor = floorTile;
    m_random = seed == 0 ? 0x9e3779b9 : seed;
    m_passage = wide ? smaller(3, smaller(width - 2, height - 4)) : 1;
    @m_tiles = array<int>(width * height, BACKGROUND);

    // Keep one tile around the dungeon, with six more columns and three
    // more rows on each side when requested. Reduce margins on small maps.
    int minWidth = useMaze ? 2 * (m_passage + 1) + 1 : m_passage + 4;
    int minHeight = useMaze ? 2 * (m_passage + 3) + 1 : m_passage + 6;
    int areaWidth = smaller(width, larger(minWidth, width - (margins ? 14 : 2)));
    int areaHeight = smaller(height, larger(minHeight, height - (margins ? 8 : 2)));

    if (useMaze) {
      maze(width, height, areaWidth, areaHeight);
    } else {
      rooms((width - areaWidth) / 2 + 1, (height - areaHeight) / 2 + 3, areaWidth - 2, areaHeight - 4);
    }

    // Shape the wall faces only after all the intersections have been dug.
    for (int tile = 2 * width; tile < width * height; ++tile) {
      if (m_tiles[tile] == m_floor && m_tiles[tile - width] == m_roof) {
        m_tiles[tile - width] = wallTile;

        if (m_tiles[tile - 2 * width] == m_roof) {
          m_tiles[tile - 2 * width] = wallTile;
        }
      }
    }

    return m_tiles;
  }
}

array<int>@ generateDungeon(int width, int height, bool maze, bool margins, bool wide,
                            int roofTile, int wallTile, int floorTile, uint seed) {
  if (width < 3 || width > 256 || height < 5 || height > 256) {
    return null;
  }
  // A4 has three rows of eight roof/wall pairs. The A5 picker offers
  // three alternate rows of eight floor tiles, starting at offset 16.
  int roof = roofTile - 5888;
  int floor = floorTile - 1552;

  if (roofTile < 5888 || roofTile >= 8192 || roof % 48 != 0 || (roof / 48) % 16 >= 8 ||
      wallTile != roofTile + 384 || floorTile < 1552 || floorTile > 1591 || floor % 16 >= 8) {
    return null;
  }

  Dungeon dungeon;
  return dungeon.generate(width, height, maze, margins, wide, roofTile, wallTile, floorTile, seed);
}
