#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/Map/Tilemap/ITileView.hpp"

#include "Editor/Project/ResourceManager.hpp"

#include "Database/Database.hpp"

CharacterSheet::CharacterSheet(std::string_view sheetName, const int tileId, const int tilesetId)
: m_characterName(sheetName)
, m_isTileId(tileId > 0) {
  if (tileId > 0) {
    const int setId = 5 + static_cast<int>(floorf(static_cast<float>(tileId) / 256));
    int id = tilesetId;
    if (id < 0 && Database::instance()->mapInfos->currentMap() && Database::instance()->mapInfos->currentMap()->map()) {
      id = Database::instance()->mapInfos->currentMap()->map()->tilesetId();
    }
    const Tileset* tileset = id >= 0 ? Database::instance()->tilesets->tileset(id) : nullptr;
    if (tileset) {
      sheetName = tileset->tilesetName(setId);
    }
    m_sheetTexture = ResourceManager::instance()->loadTilesetImage(sheetName);
  } else if (!sheetName.empty()) {
    // ImageManager.isBigCharacter / isObjectCharacter: the leading run of '!' and '$' holds '$' / '!'
    for (const auto c : sheetName) {
      if (c == '$') {
        m_isSingleCharacter = true;
      } else if (c == '!') {
        m_noShift6_noHalfTransInBush = true;
      } else {
        break;
      }
    }
    m_sheetTexture = ResourceManager::instance()->loadCharacterImage(sheetName);
  }
}

int CharacterSheet::characterWidth() const { return m_isTileId ? m_sheetTexture.width() / patternCountForTile() : m_sheetTexture.width() / patternCount(); }

int CharacterSheet::characterHeight() const { return m_isTileId ? m_sheetTexture.height() / directionCountForTile() : m_sheetTexture.height() / directionCount(); }

SimpleRect CharacterSheet::getRectForCharacter(int character, int pattern, Direction direction) const {
  if (!m_sheetTexture) {
    return {};
  }
  const auto CharacterSpriteWidth = characterWidth();
  const auto CharacterSpriteHeight = characterHeight();
  const auto CharacterAtlasWidth = m_isSingleCharacter ? m_sheetTexture.width() : m_sheetTexture.width() / 4;
  const auto CharacterAtlasHeight = m_isSingleCharacter ? m_sheetTexture.height() : m_sheetTexture.height() / 2;
  const auto charX = static_cast<float>((character % (m_sheetTexture.width() / CharacterAtlasWidth)) * CharacterAtlasWidth);
  const auto charY = static_cast<float>((character / (m_sheetTexture.width() / CharacterAtlasWidth)) * CharacterAtlasHeight);
  const auto patternOffset = static_cast<float>(pattern * CharacterSpriteWidth);
  const auto directionOffset = direction != Direction::Retain ? (((static_cast<int>(direction) - 2) / 2) * CharacterSpriteHeight) : 0.f;

  return {
      PointF{(charX + patternOffset) / m_sheetTexture.width(), (charY + directionOffset) / m_sheetTexture.height()},
      PointF{(charX + patternOffset + CharacterSpriteWidth) / m_sheetTexture.width(), (charY + directionOffset + CharacterSpriteHeight) / m_sheetTexture.height()},
  };
}

SimpleRect CharacterSheet::getRectForTile(const int tileId) const {
  if (!m_sheetTexture) {
    return {};
  }

  // Tiles in the tileset's sheets are the project's tile size
  const int CharacterSpriteWidth = ITileView::projectTileSize();
  const int CharacterSpriteHeight = ITileView::projectTileSize();

  // Use 256-tile pages, assuming 16x16 tiles per page
  int tileX = fmod(floorf(tileId / 128), 2) * 8 + tileId % 8;
  int tileY = fmodf(floorf(tileId % 256 / 8), 16);

  // Compute pixel coordinates
  float tileU0 = tileX * CharacterSpriteWidth;
  float tileV0 = tileY * CharacterSpriteHeight;
  float tileU1 = tileU0 + static_cast<float>(CharacterSpriteWidth);
  float tileV1 = tileV0 + static_cast<float>(CharacterSpriteHeight);

  // Normalize UVs
  tileU0 /= m_sheetTexture.width();
  tileV0 /= m_sheetTexture.height();
  tileU1 /= m_sheetTexture.width();
  tileV1 /= m_sheetTexture.height();

  return {PointF{tileU0, tileV0}, PointF{tileU1, tileV1}};
}
