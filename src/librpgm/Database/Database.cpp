#include "Database/Database.hpp"
#include "Database/EditStamp.hpp"
#include "Database/ProjectFiles.hpp"

#include "Database/Serializable/FileQueue.hpp"

#include "Database/Serializable/ActorsSerializer.hpp"
#include "Database/Serializable/AnimationsSerializer.hpp"
#include "Database/Serializable/ArmorsSerializer.hpp"
#include "Database/Serializable/ClassesSerializer.hpp"
#include "Database/Serializable/CommonEventsSerializer.hpp"
#include "Database/Serializable/EnemiesSerializer.hpp"
#include "Database/Serializable/ItemsSerializer.hpp"
#include "Database/Serializable/MapInfosSerializer.hpp"
#include "Database/Serializable/MapSerializer.hpp"
#include "Database/Serializable/SkillsSerializer.hpp"
#include "Database/Serializable/StatesSerializer.hpp"
#include "Database/Serializable/SystemSerializer.hpp"
#include "Database/Serializable/TilesetsSerializer.hpp"
#include "Database/Serializable/TroopsSerializer.hpp"
#include "Database/Serializable/WeaponsSerializer.hpp"

Database* Database::m_instance = nullptr;

namespace rpgm {
DatabaseDocuments* activeDocuments(const std::filesystem::path& directory) {
  const auto* db = Database::instance();
  if (!db || !db->documents || db->documents->directory() != directory.lexically_normal())
    return nullptr;
  return db->documents.get();
}

void syncRecordName(const std::filesystem::path& file, size_t slot, std::string_view name) {
  if (!activeDocuments(file.parent_path()))
    return;
  auto& db = *Database::instance();
  const auto sync = [&](auto& rows) {
    // Both serializers preserve null slots. A filtered view's row number
    // can differ from the source slot.
    if (slot >= rows.size() || !rows[slot].isValid() || rows[slot].name() == name)
      return;
    const EditStamp::Loading loading;
    rows[slot].setName(std::string(name));
  };
  if (db.actors && file.filename() == "Actors.json")
    sync(db.actors->actorList());
  else if (db.items && file.filename() == "Items.json")
    sync(db.items->items());
}

std::shared_ptr<Database> openDatabase(const std::shared_ptr<DatabaseDocuments>& documents, const std::filesystem::path& marker, bool mz, const nlohmann::ordered_json* events) {
  const auto& directory = documents->directory();
  const auto root = directory.parent_path();
  auto version = ProjectFiles::readVersion(marker);
  std::string number = version ? version->version : std::string{};
  if (auto space = number.find(' '); space != std::string::npos)
    number.erase(0, space + 1);
  auto db = std::make_shared<Database>(root.string(), marker.string(), number, mz, Database::Purpose::CommandFormatting);
  db->documents = documents;
  auto& queue = FileQueue::instance();
  queue.setBasepath(root.string());
  const auto sets = documents->find(directory / "Tilesets.json");
  db->load(sets ? &sets->value() : nullptr, events);
  return db;
}
} // namespace rpgm

Database::Database(const std::string_view _projectBasePath, const std::string_view _projectFilePath, const std::string_view _projectVersion, const bool isMZ, Purpose purpose)
: projectVersion(_projectVersion)
, projectFilePath(_projectFilePath)
, basePath(_projectBasePath)
, m_isMZ(isMZ) {
  if (purpose == Purpose::CommandFormatting)
    m_references.emplace();
  // Initialize the queue before a static Database could register its destructor.
  auto& files = FileQueue::instance();
  if (m_instance)
    files.reset();
  m_instance = this;
  IModifiable::anyModified().connect<&Database::onAnyModifiableModified>(this);
}

Database::~Database() {
  if (m_instance == this) {
    // Enqueued completions capture this database and its map entries.
    FileQueue::instance().reset();
    m_instance = nullptr;
  }
  IModifiable::anyModified().disconnect<&Database::onAnyModifiableModified>(this);
}

void Database::load(const nlohmann::ordered_json* tilesetsIndex, const nlohmann::ordered_json* eventsIndex) {
  config.load(basePath / "editor/config.json");
  (void)TransientSettingsManager::instance().load(basePath / ".ore/transient.json");

  auto enqueue = [this](auto reader, FileQueue::TaskCallback ready) {
    if (documents)
      reader->setInput(documents->find(basePath / reader->filepath()));
    FileQueue::instance().enqueue(reader, ready);
  };
  RPGM_INFO("Queue MapInfo definitions for load...");
  enqueue(std::make_shared<MapInfosSerializer>("data/MapInfos.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    mapInfos = std::dynamic_pointer_cast<MapInfosSerializer>(serializer)->data();
    mapInfos->buildTree(true);
    mapInfos->connectSignals();
    emit_signal(mapInfosLoaded());
    RPGM_INFO("MapInfo definitions loaded");
  });

  RPGM_INFO("Queue Actor definitions for load...");
  enqueue(std::make_shared<ActorsSerializer>("data/Actors.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    actors = std::dynamic_pointer_cast<ActorsSerializer>(serializer)->data();
    emit_signal(actorsLoaded());
    RPGM_INFO("Actor definitions loaded");
  });

  RPGM_INFO("Queue Class definitions for load...");
  enqueue(std::make_shared<ClassesSerializer>("data/Classes.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    classes = std::dynamic_pointer_cast<ClassesSerializer>(serializer)->data();
    emit_signal(classesLoaded());
    RPGM_INFO("Class definitions loaded");
  });

  RPGM_INFO("Queue Skill definitions for load...");
  enqueue(std::make_shared<SkillsSerializer>("data/Skills.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    skills = std::dynamic_pointer_cast<SkillsSerializer>(serializer)->data();
    emit_signal(skillsLoaded());
    RPGM_INFO("Skill definitions loaded");
  });

  RPGM_INFO("Queue Item definitions for load...");
  enqueue(std::make_shared<ItemsSerializer>("data/Items.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    items = std::dynamic_pointer_cast<ItemsSerializer>(serializer)->data();
    emit_signal(itemsLoaded());
    RPGM_INFO("Item definitions loaded");
  });

  RPGM_INFO("Queue Weapon definitions for load...");
  enqueue(std::make_shared<WeaponsSerializer>("data/Weapons.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    weapons = std::dynamic_pointer_cast<WeaponsSerializer>(serializer)->data();
    emit_signal(weaponsLoaded());
    RPGM_INFO("Weapon definitions loaded");
  });

  RPGM_INFO("Queue Armor definitions for load...");
  enqueue(std::make_shared<ArmorsSerializer>("data/Armors.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    armors = std::dynamic_pointer_cast<ArmorsSerializer>(serializer)->data();
    emit_signal(armorsLoaded());
    RPGM_INFO("Armor definitions loaded");
  });

  RPGM_INFO("Queue Enemy definitions for load...");
  enqueue(std::make_shared<EnemiesSerializer>("data/Enemies.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    enemies = std::dynamic_pointer_cast<EnemiesSerializer>(serializer)->data();
    emit_signal(enemiesLoaded());
    RPGM_INFO("Enemy definitions loaded");
  });

  RPGM_INFO("Queue Troop definitions for load...");
  enqueue(std::make_shared<TroopsSerializer>("data/Troops.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    troops = std::dynamic_pointer_cast<TroopsSerializer>(serializer)->data();
    emit_signal(troopsLoaded());
    RPGM_INFO("Troop definitions loaded");
  });

  RPGM_INFO("Queue State definitions for load...");
  enqueue(std::make_shared<StatesSerializer>("data/States.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    states = std::dynamic_pointer_cast<StatesSerializer>(serializer)->data();
    emit_signal(statesLoaded());
    RPGM_INFO("State definitions loaded");
  });

  if (m_references) {
    // Event commands need names, never animation frames, terrain flags or
    // nested command lists. Keep these indexes out of the editable collections.
    auto& queue = FileQueue::instance();
    queue.enqueueRecordNames("data/Animations.json", [this](auto names) { m_references->animations = std::move(names); });
    if (!rpgm::indexRecordNames(tilesetsIndex, m_references->tilesets))
      queue.enqueueRecordNames("data/Tilesets.json", [this](auto names) { m_references->tilesets = std::move(names); });
    if (!rpgm::indexRecordNames(eventsIndex, m_references->commonEvents))
      queue.enqueueRecordNames("data/CommonEvents.json", [this](auto names) { m_references->commonEvents = std::move(names); });
  } else {
    RPGM_INFO("Queue Animation definitions for load...");
    enqueue(std::make_shared<AnimationsSerializer>("data/Animations.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
      animations = std::dynamic_pointer_cast<AnimationsSerializer>(serializer)->data();
      emit_signal(animationsLoaded());
      RPGM_INFO("Animation definitions loaded");
    });

    RPGM_INFO("Queue Tileset definitions for load...");
    enqueue(std::make_shared<TilesetsSerializer>("data/Tilesets.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
      tilesets = std::dynamic_pointer_cast<TilesetsSerializer>(serializer)->data();
      emit_signal(tilesetsLoaded());
      RPGM_INFO("Tileset definitions loaded");
    });

    RPGM_INFO("Queue CommonEvent definitions for load...");
    enqueue(std::make_shared<CommonEventsSerializer>("data/CommonEvents.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
      commonEvents = std::dynamic_pointer_cast<CommonEventsSerializer>(serializer)->data();
      emit_signal(commonEventsLoaded());
      RPGM_INFO("CommonEvent definitions loaded");
    });
  }

  RPGM_INFO("Queue System definitions for load...");
  enqueue(std::make_shared<SystemSerializer>("data/System.json"), [this](const std::shared_ptr<ISerializable>& serializer) {
    system = std::dynamic_pointer_cast<SystemSerializer>(serializer)->data();
    emit_signal(systemLoaded());
    RPGM_INFO("System definitions loaded");
  });

  RPGM_INFO("Queue Map001 localization file...");
  locales = Locales();
  locales->loadMap(basePath / "locales/en/Map0001.json");
  emit_signal(localesLoaded());

  RPGM_INFO("Loading Plugins...");
  plugins = Plugins::load(basePath / "js/plugins.js");
  emit_signal(pluginsLoaded());
  RPGM_INFO("Loading GameConstants");
  gameConstants = GameConstants::load(basePath / "data/Constants.json");
  emit_signal(gameConstantsLoaded());
  RPGM_INFO("Loading Templates");
  templates = Templates::load(basePath / "data/Templates.json");
  emit_signal(templatesLoaded());

  RPGM_INFO("Loading Documentation");
  docs = Docs::load(basePath / "editor/Documentation.json");
  emit_signal(docsLoaded());
}

void Database::serializeProject() {
  if (m_references)
    return;
  if (!actors || !classes || !skills || !items || !weapons || !armors || !enemies || !troops || !states || !animations || !tilesets || !commonEvents || !system || !mapInfos || !plugins ||
      !gameConstants || !docs || !templates || !locales) {
    return;
  }

  // The files are written in the background from copies taken now, edits made meanwhile stay unsaved
  const auto savedAt = EditStamp::current();

  serializeSettings();
  if (gameConstants->generateJS) {
    gameConstants->generateConstantsJS(basePath / "js/Constants.js");
  }

  FileQueue::instance().enqueue(std::make_shared<CommonEventsSerializer>(*commonEvents, "data/CommonEvents.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    commonEvents->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("CommonEvents saved");
  });
  FileQueue::instance().enqueue(std::make_shared<SystemSerializer>(*system, "data/System.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    system->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("System saved");
  });
  FileQueue::instance().enqueue(std::make_shared<MapInfosSerializer>(*mapInfos, "data/MapInfos.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    mapInfos->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("MapInfos saved");
  });
  FileQueue::instance().enqueue(std::make_shared<ActorsSerializer>(*actors, "data/Actors.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    actors->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Actors saved");
  });
  FileQueue::instance().enqueue(std::make_shared<ClassesSerializer>(*classes, "data/Classes.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    classes->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Classes saved");
  });
  FileQueue::instance().enqueue(std::make_shared<SkillsSerializer>(*skills, "data/Skills.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    skills->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Skills saved");
  });
  FileQueue::instance().enqueue(std::make_shared<ItemsSerializer>(*items, "data/Items.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    items->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Items saved");
  });
  FileQueue::instance().enqueue(std::make_shared<WeaponsSerializer>(*weapons, "data/Weapons.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    weapons->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Weapons saved");
  });
  FileQueue::instance().enqueue(std::make_shared<ArmorsSerializer>(*armors, "data/Armors.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    armors->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Armors saved");
  });
  FileQueue::instance().enqueue(std::make_shared<EnemiesSerializer>(*enemies, "data/Enemies.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    enemies->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Enemies saved");
  });
  FileQueue::instance().enqueue(std::make_shared<TroopsSerializer>(*troops, "data/Troops.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    troops->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Troops saved");
  });
  FileQueue::instance().enqueue(std::make_shared<StatesSerializer>(*states, "data/States.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    states->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("States saved");
  });
  FileQueue::instance().enqueue(std::make_shared<AnimationsSerializer>(*animations, "data/Animations.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    animations->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Animations saved");
  });
  FileQueue::instance().enqueue(std::make_shared<TilesetsSerializer>(*tilesets, "data/Tilesets.json"), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    tilesets->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Tilesets saved");
  });

  /* TODO: Implement Serializers */
  plugins->serialize(basePath / "js/plugins.js");
  gameConstants->serialize(basePath / "data/Constants.json");

  for (const auto& map : mapInfos->mapInfos()) {
    if (!map) {
      continue;
    }

    if (map->isMapModified()) {
      FileQueue::instance().enqueue(std::make_shared<MapSerializer>(map->map()->clone(), map->id(), std::format("data/Map{:03}.json", map->id())),
                                    [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
                                      int mapId = std::dynamic_pointer_cast<MapSerializer>(serializer)->mapId();
                                      // The map counts as saved once its own file is written, not with MapInfos.json
                                      if (MapInfo* info = mapInfos->map(mapId); info && info->mapLoaded()) {
                                        info->map()->markSaved(savedAt);
                                        emit_signal(databaseModified());
                                      }
                                      RPGM_INFO("Map{:03} saved", mapId);
                                    });
    }
  }
}

void Database::createEmptyProject(const std::string_view gameTitle, const std::string_view locale) {
  gameConstants.emplace();
  commonEvents.emplace();
  system.emplace();
  system->setGameTitle(gameTitle.data());
  system->setLocale(locale.data());
  mapInfos.emplace();
  actors.emplace();
  classes.emplace();
  skills.emplace();
  items.emplace();
  weapons.emplace();
  armors.emplace();
  enemies.emplace();
  troops.emplace();
  states.emplace();
  animations.emplace();
  tilesets.emplace();
  plugins.emplace();
}
