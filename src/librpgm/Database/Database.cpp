#include "Database/Database.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/EditStamp.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/ProjectFiles.hpp"
#include <algorithm>
#include <limits>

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
  if (!db || !db->documents || db->documents->directory() != directory.lexically_normal()) {
    return nullptr;
  }

  return db->documents.get();
}

void syncRecordName(const std::filesystem::path& file, size_t slot, std::string_view name) {
  if (!activeDocuments(file.parent_path())) {
    return;
  }

  auto& db = *Database::instance();
  const auto sync = [&](auto& rows) {
    // Both serializers preserve null slots. A filtered view's row number
    // can differ from the source slot.
    if (slot >= rows.size() || !rows[slot].isValid() || rows[slot].name() == name) {
      return;
    }

    const EditStamp::Loading loading;
    rows[slot].setName(std::string(name));
  };

  if (db.actors && file.filename() == "Actors.json") {
    sync(db.actors->actorList());
  } else if (db.items && file.filename() == "Items.json") {
    sync(db.items->items());
  }
}

std::shared_ptr<Database> openDatabase(const std::shared_ptr<DatabaseDocuments>& documents, const std::filesystem::path& marker, bool mz, const nlohmann::ordered_json* events) {
  const auto& directory = documents->directory();
  const auto root = directory.parent_path();
  auto version = ProjectFiles::readVersion(marker);
  std::string number = version ? version->version : std::string{};
  if (auto space = number.find(' '); space != std::string::npos) {
    number.erase(0, space + 1);
  }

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
  if (purpose == Purpose::CommandFormatting) {
    m_references.emplace();
  }

  // Initialize the queue before a static Database could register its destructor.
  auto& files = FileQueue::instance();
  if (m_instance) {
    files.reset();
  }

  rpgm::DatabaseGeneration::advance();
  m_instance = this;
  IModifiable::anyModified().connect<&Database::onAnyModifiableModified>(this);
}

Database::~Database() {
  if (m_instance == this) {
    // Enqueued completions capture this database and its map entries.
    FileQueue::instance().reset();
    m_instance = nullptr;
    rpgm::DatabaseGeneration::advance();
  }

  IModifiable::anyModified().disconnect<&Database::onAnyModifiableModified>(this);
}

namespace {
using ExtensionJson = nlohmann::ordered_json;

bool integer(const ExtensionJson& value) {
  return value.is_number_integer() && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max();
}

bool validConstants(const ExtensionJson& object) {
  const ExtensionJson known = GameConstants{};
  for (const auto& [key, value] : object.items()) {
    if (!known.contains(key)) {
      continue;
    }

    if (key == "generateJS") {
      if (!value.is_boolean()) {
        return false;
      }
    } else {
      if (!value.is_array()) {
        return false;
      }

      for (const auto& pair : value) {
        if (!pair.is_array() || pair.size() != 2 || !integer(pair[0]) || !pair[1].is_string()) {
          return false;
        }
      }
    }
  }

  return true;
}

bool validTopic(const ExtensionJson& topic) {
  for (auto key : {"names", "texts"}) {
    if (!topic.contains(key) || !topic[key].is_array() || !std::ranges::all_of(topic[key], [](const ExtensionJson& text) {
          return text.is_string();
        })) {
      return false;
    }
  }

  return topic["names"].size() == topic["texts"].size();
}

bool validTemplate(const ExtensionJson& entry) {
  for (auto key : {"name", "note", "commands"}) {
    if (entry.contains(key) && !entry[key].is_string()) {
      return false;
    }
  }

  if (entry.contains("id") && !integer(entry["id"])) {
    return false;
  }

  if (entry.contains("type") && (!integer(entry["type"]) || entry["type"] < 0 || entry["type"] > 3)) {
    return false;
  }

  return !entry.contains("parameters") || (entry["parameters"].is_array() && std::ranges::all_of(entry["parameters"], integer));
}

template <class T>
std::optional<T> readExtension(const std::filesystem::path& path, const char* key, bool (*valid)(const ExtensionJson&)) {
  rpgm::SettingsFile file;
  ExtensionJson object;
  if (!file.read(path, object)) {
    return std::nullopt;
  }

  if (!file.existed()) {
    return T{};
  }

  const auto it = object.find(key);
  if (it == object.end() || !it->is_array() || !std::ranges::all_of(*it, [valid](const auto& item) {
        return item.is_object() && valid(item);
      })) {
    return std::nullopt;
  }

  return object.get<T>();
}
} // namespace

void Database::load(const nlohmann::ordered_json* tilesetsIndex, const nlohmann::ordered_json* eventsIndex) {
  if (m_instance == this) {
    rpgm::DatabaseGeneration::advance();
  }

  const bool extensions = rpgm::projectExtensionsEnabled(basePath);
  config.clear();
  if (extensions && !config.load(basePath / "oreconfig/config.json")) {
    RPGM_WARN("Could not load project settings");
  }

  if (!TransientSettingsManager::instance().loadProject(basePath)) {
    RPGM_WARN("Could not load workspace settings");
  }

  auto enqueue = [this](auto reader, FileQueue::TaskCallback ready) {
    if (documents) {
      reader->setInput(documents->find(basePath / reader->filepath()));
    }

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
    queue.enqueueRecordNames("data/Animations.json", [this](auto names) {
      m_references->animations = std::move(names);
    });

    if (!rpgm::indexRecordNames(tilesetsIndex, m_references->tilesets)) {
      queue.enqueueRecordNames("data/Tilesets.json", [this](auto names) {
        m_references->tilesets = std::move(names);
      });
    }

    if (!rpgm::indexRecordNames(eventsIndex, m_references->commonEvents)) {
      queue.enqueueRecordNames("data/CommonEvents.json", [this](auto names) {
        m_references->commonEvents = std::move(names);
      });
    }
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

  RPGM_INFO("Loading Plugins...");
  plugins = Plugins::load(basePath / "js/plugins.js");
  emit_signal(pluginsLoaded());

  gameConstants.reset();
  templates.reset();
  docs.reset();
  locales.reset();
  m_constantsSource.clear();
  m_constantsFile = {};
  if (!extensions) {
    return;
  }

  locales.emplace();
  locales->loadMap(basePath / "locales/en/Map0001.json");
  emit_signal(localesLoaded());
  if (m_constantsFile.read(basePath / "data/Constants.json", m_constantsSource) && validConstants(m_constantsSource)) {
    gameConstants = m_constantsSource.get<GameConstants>();
  } else {
    RPGM_WARN("Invalid game constants");
  }

  emit_signal(gameConstantsLoaded());
  templates = readExtension<Templates>(basePath / "data/Templates.json", "templates", validTemplate);
  if (!templates) {
    RPGM_WARN("Invalid templates");
  }

  emit_signal(templatesLoaded());
  docs = readExtension<Docs>(basePath / "oreconfig/Documentation.json", "docs", validTopic);
  if (!docs) {
    RPGM_WARN("Invalid documentation");
  }

  emit_signal(docsLoaded());
}

bool Database::serializeSettings() {
  bool success = true;
  if (rpgm::projectExtensionsEnabled(basePath)) {
    success = config.serialize(basePath / "oreconfig/config.json");
  }

  auto& workspace = TransientSettingsManager::instance();
  if (workspace.isDirty() && !workspace.saveProject(basePath)) {
    success = false;
  }

  return success;
}

void Database::serializeProject() {
  if (m_references) {
    return;
  }

  if (!actors || !classes || !skills || !items || !weapons || !armors || !enemies || !troops || !states || !animations || !tilesets || !commonEvents || !system || !mapInfos || !plugins) {
    return;
  }

  // The files are written in the background from copies taken now, edits made meanwhile stay unsaved
  const auto savedAt = EditStamp::current();

  if (!serializeSettings()) {
    RPGM_WARN("Could not save project settings");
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
  if (gameConstants && rpgm::projectExtensionsEnabled(basePath)) {
    auto constants = m_constantsSource;
    if (!constants.is_object()) {
      constants = ExtensionJson::object();
    }

    constants.update(ExtensionJson(*gameConstants));
    if (!m_constantsFile.write(basePath / "data/Constants.json", constants)) {
      RPGM_WARN("Could not save game constants");
    } else if (gameConstants->generateJS) {
      gameConstants->generateConstantsJS(basePath / "js/Constants.js");
    }
  }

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
  if (!TransientSettingsManager::instance().loadProject(basePath)) {
    RPGM_WARN("Could not load workspace settings");
  }

  config.clear();
  gameConstants.reset();
  templates.reset();
  docs.reset();
  locales.reset();
  m_constantsFile = {};
  m_constantsSource.clear();
  if (rpgm::projectExtensionsEnabled(basePath)) {
    gameConstants.emplace();
  }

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
