#pragma once

#include "Database/Event.hpp"
#include "Editor/Graphics/CharacterSheet.hpp"
#include "Editor/MapEditor.hpp"
#include "Editor/MapEditor/GameCharacter.hpp"

struct MapEditor;

/**
 * An event on the map editor: a GameCharacter that moves as the game's would, drawn as the game draws it.
 */
class MapEvent final : public IEventRenderer, public GameCharacter {
public:
  MapEvent() = delete;
  MapEvent(const MapEvent&) = delete;
  MapEvent(MapEvent&&) = delete;
  MapEvent& operator=(const MapEvent&) = delete;
  MapEvent& operator=(MapEvent&&) = delete;
  void draw(float mapScale, bool isHovered, bool selected, bool halfAlpha, bool updateOnly) override;
  void setupPageSettings() {
    if (page()) {
      m_characterSheet = CharacterSheet(page()->image().characterName(), page()->image().tileId());
      m_sheetTilesetId = -1; // Tile images are reloaded from this event's map's tileset when drawn
      setImage(std::string(page()->image().characterName()), page()->image().characterIndex());
      if (m_originalDirection != page()->image().direction()) {
        m_originalDirection = page()->image().direction();
        setDirectionFix(false);
        setDirection(page()->image().direction());
      }
      if (m_originalPattern != page()->image().pattern()) {
        setOriginalPattern(page()->image().pattern());
        setPattern(page()->image().pattern());
      }
      setMoveFrequency(static_cast<int>(page()->moveFrequency()));
      setMoveSpeed(static_cast<int>(page()->moveSpeed()));
      setPriorityType(page()->priorityType());
      setThrough(page()->through());
      setWalkAnime(page()->walkAnime());
      setStepAnime(page()->stepAnime());
      setDirectionFix(page()->directionFix());
      setMoveRoute(&page()->moveRoute());
      setMoveType(page()->moveType());
      m_trigger = page()->trigger();
      page()->image().modified().connect<&MapEvent::onModified>(this);
      page()->modified().connect<&MapEvent::onModified>(this);
    }
  }
  void setPage(const int idx) override {
    if (idx == m_page) {
      return;
    }

    if (page()) {
      page()->image().modified().disconnect<&MapEvent::onModified>(this);
      page()->modified().disconnect<&MapEvent::onModified>(this);
    }
    m_page = idx;
    setupPageSettings();
  }

  void setMapEditor(MapEditor* mapEditor);

  EventPage* page() const override { return m_event->page(m_page); }
  int pageIndex() const override { return m_page; }

  // Where the event is drawn, between tiles while it moves
  double x() const override { return m_realX; }
  double y() const override { return m_realY; }

  int screenZ() const override { return static_cast<int>(page()->priorityType()) * 2 + 1; }
  uint32_t spriteId() const override { return m_spriteId; }
  bool isThrough() const override { return GameCharacter::isThrough(); }

  /**
   * The event this renderer draws, for telling it apart from the others on the map.
   */
  [[nodiscard]] const Event* event() const { return m_event; }

protected:
  friend class IEventRenderer* IEventRenderer::create(Event* ev);
  explicit MapEvent(Event* event);
  void eventPointerInvalidated() override;
  [[nodiscard]] bool isNearTheScreen() const override;

  double scrolledX() const;
  double scrolledY() const;

  void clearPageSettings();

private:
  /**
   * The map editor's map, as the map a GameCharacter moves on.
   */
  class World final : public ICharacterWorld {
  public:
    MapEditor* mapEditor{nullptr};
    [[nodiscard]] bool isValid(double x, double y) const override;
    [[nodiscard]] bool isPassable(double x, double y, Direction d) const override;
    [[nodiscard]] bool isCollidedWithCharacters(double x, double y, const GameCharacter& self) const override;
    [[nodiscard]] double roundX(double x) const override;
    [[nodiscard]] double roundY(double y) const override;
    [[nodiscard]] double deltaX(double x1, double x2) const override;
    [[nodiscard]] double deltaY(double y1, double y2) const override;
    [[nodiscard]] double playerX() const override;
    [[nodiscard]] double playerY() const override;
    [[nodiscard]] bool isLadder(double x, double y) const override;
    [[nodiscard]] bool isBush(double x, double y) const override;
  };

  MapEditor* m_mapEditor = nullptr;
  World m_world;
  CharacterSheet m_characterSheet;
  int m_sheetTilesetId{-1}; // Tileset m_characterSheet's tile image was loaded from
  uint32_t m_spriteId = mSpriteId++;
  int m_page{0};
  Direction m_originalDirection{Direction::Retain};
  static uint32_t mSpriteId;
  EventTriggerType m_trigger{EventTriggerType::Action_Button};
  bool m_prisonMode{false};

  float m_lastFrameTime = 0.f;
  void onModified(IModifiable*) { setupPageSettings(); }

  bool m_signalConnected{false};
};
