#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseGeneration.hpp"
#include "Database/Docs.hpp"
#include "Database/EditStamp.hpp"
#include "Database/GameConstants.hpp"
#include "Database/Globals.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/ProjectFiles.hpp"
#include "Database/RecordNameChange.hpp"
#include "Database/RecordNames.hpp"
#include "Database/Templates.hpp"
#include "Database/TroopNameScope.hpp"
#include "Utils/SignalSlot.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

namespace {
struct NameUpdates {
  unsigned depth{};
  bool changed{};
  std::optional<RecordNameChange> single;
};

NameUpdates& nameUpdates() {
  static thread_local NameUpdates updates;
  return updates;
}

void notifyNames(std::optional<RecordNameChange> change) {
  auto& updates = nameUpdates();
  if (updates.depth != 0) {
    updates.single = updates.changed ? std::nullopt : change;
    updates.changed = true;
    return;
  }

  emit_signal(recordNameChanged(), change);
}
} // namespace

RecordNameSignal& recordNameChanged() {
  static RecordNameSignal signal;
  return signal;
}

RecordNameBatch::RecordNameBatch() {
  ++nameUpdates().depth;
}

RecordNameBatch::~RecordNameBatch() {
  auto& updates = nameUpdates();
  --updates.depth;
  if (updates.depth == 0 && std::exchange(updates.changed, false)) {
    emit_signal(recordNameChanged(), std::exchange(updates.single, std::nullopt));
  }
}

void syncSystemNames(const std::filesystem::path& file, const nlohmann::ordered_json& data) {
  if (file.filename() != files::SYSTEM || activeDocuments(file.parent_path()) == nullptr || !data.is_object()) {
    return;
  }

  auto& db = *Database::instance();
  if (!db.system || db.commandReferences() == nullptr) {
    return;
  }

  // Single renames only invalidate commands referring to that ID.
  std::optional<RecordNameChange> change;
  bool bulk = false;
  const auto sync = [&](std::string_view key, SearchType type, const std::vector<std::string>& current, auto setter) {
    const auto rows = data.find(key);
    if (rows != data.end() && !rows->is_array()) {
      return;
    }

    const std::size_t size = rows == data.end() ? 0 : rows->size();
    bool changed = size != current.size();
    for (std::size_t slot = 0; slot < size; ++slot) {
      const auto* name = rows->at(slot).get_ptr<const std::string*>();
      if (name == nullptr) {
        return;
      }

      if (slot >= current.size() || *name != current.at(slot)) {
        bulk |= changed || change.has_value() || slot == 0 || !std::in_range<int>(slot);
        if (!bulk) {
          change = RecordNameChange{.type = type, .id = static_cast<int>(slot)};
        }

        changed = true;
      }
    }

    if (changed) {
      bulk |= size != current.size();
      const EditStamp::Loading loading;
      (db.system.value().*setter)(size == 0 ? std::vector<std::string>{} : rows->get<std::vector<std::string>>());
    }
  };

  sync("switches", SearchType::Switch, db.system->switches(), &System::setSwitches);
  sync("variables", SearchType::Variable, db.system->variables(), &System::setVariables);
  if (bulk || change) {
    notifyNames(bulk ? std::nullopt : change);
  }
}

void syncRecordName(const std::filesystem::path& file, std::size_t slot, std::optional<std::string_view> name) {
  if (slot == 0 || !std::in_range<int>(slot) || activeDocuments(file.parent_path()) == nullptr) {
    return;
  }

  const auto id = static_cast<int>(slot);
  auto& db = *Database::instance();
  const auto sync = [&](auto& rows, SearchType type) {
    {
      const EditStamp::Loading loading;
      if (slot >= rows.size()) {
        if (!name || !db.m_references) {
          return;
        }

        rows.resize(slot + 1);
      }

      auto& record = rows.at(slot);
      // Only the formatting database mirrors draft slots. Retain the other
      // fields on removal so undo can reactivate the same record.
      const bool presenceChanged = db.m_references && record.isValid() != name.has_value();
      if (presenceChanged) {
        if (name) {
          record.setId(id);
        }

        if constexpr (requires { record.setValid(true); }) {
          record.setValid(name.has_value());
        } else {
          record.setIsValid(name.has_value());
        }
      }

      if (record.isValid() && name && record.name() != *name) {
        record.setName(std::string(*name));
      } else if (!presenceChanged) {
        return;
      }
    }

    notifyNames(RecordNameChange{.type = type, .id = id});
  };

  const auto syncIndex = [&](RecordNames& names, SearchType type) {
    if (name) {
      const auto entry = names.find(id);
      if (entry != names.end() && entry->second == *name) {
        return;
      }

      names.insert_or_assign(id, *name);
    } else if (names.erase(id) == 0) {
      return;
    }

    notifyNames(RecordNameChange{.type = type, .id = id});
  };

  const auto catalogue = file.filename();
  if (db.actors && catalogue == files::ACTORS) {
    sync(db.actors->actorList(), SearchType::Actor);
  } else if (db.items && catalogue == files::ITEMS) {
    sync(db.items->items(), SearchType::Items);
  } else if (db.classes && catalogue == files::CLASSES) {
    sync(db.classes->classes(), SearchType::Class);
  } else if (db.skills && catalogue == files::SKILLS) {
    sync(db.skills->skills(), SearchType::Skill);
  } else if (db.weapons && catalogue == files::WEAPONS) {
    sync(db.weapons->weapons(), SearchType::Weapons);
  } else if (db.armors && catalogue == files::ARMORS) {
    sync(db.armors->armors(), SearchType::Armors);
  } else if (db.enemies && catalogue == files::ENEMIES) {
    sync(db.enemies->enemies(), SearchType::Enemy);
  } else if (db.troops && catalogue == files::TROOPS) {
    sync(db.troops->troops(), SearchType::Troop);
  } else if (db.states && catalogue == files::STATES) {
    sync(db.states->states(), SearchType::State);
  } else if (db.m_references && catalogue == files::ANIMATIONS) {
    syncIndex(db.m_references->animations, SearchType::Animation);
  } else if (db.m_references && catalogue == files::COMMON_EVENTS) {
    syncIndex(db.m_references->commonEvents, SearchType::CommonEvent);
  } else if (db.m_references && catalogue == files::TILESETS) {
    syncIndex(db.m_references->tilesets, SearchType::Tileset);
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
  const auto sets = documents->find(directory / rpgm::files::TILESETS);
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

namespace rpgm {
thread_local const TroopNameScope* TroopNameScope::current{};

TroopNameScope::TroopNameScope(const Database& database, std::span<const std::string> names)
: m_database(database)
, m_names(names)
, m_previous(current) {
  current = this;
}

TroopNameScope::~TroopNameScope() {
  current = m_previous;
}

std::string TroopNameScope::label(const Database& database, int troopId, int slot) {
  if (slot < 0) {
    return database.troopMemberName(troopId, slot);
  }

  std::string name;
  if (troopId > 0) {
    name = database.troopMemberName(troopId, slot);
  } else if (current != nullptr && &current->m_database == &database && std::cmp_less(slot, current->m_names.size())) {
    name = current->m_names.subspan(static_cast<std::size_t>(slot)).front();
  }

  const auto number = std::format("#{}", static_cast<long long>(slot) + 1);
  return name.empty() || name == Database::INVALID_DATA_NAME ? number : number + " " + name;
}
} // namespace rpgm

thread_local const Database::EventNameScope* Database::EventNameScope::current{};

Database::EventNameScope::EventNameScope(const Database& database, const nlohmann::ordered_json* events, const nlohmann::ordered_json* draft)
: m_database(database)
, m_events(events)
, m_draft(draft)
, m_previous(current) {
  current = this;
}

Database::EventNameScope::~EventNameScope() {
  current = m_previous;
}

std::string Database::eventLabel(const nlohmann::ordered_json& event) {
  const auto name = event.find("name");
  if (name != event.end() && name->is_string()) {
    return name->get<std::string>();
  }

  return event.is_object() ? std::string{} : std::string{INVALID_DATA_NAME};
}

std::string Database::eventName(const int id) const {
  const auto* names = EventNameScope::current;
  if (names != nullptr && &names->m_database == this) {
    if (const auto* draft = names->m_draft; draft != nullptr && draft->contains("id") && draft->at("id") == id) {
      return eventLabel(*draft);
    }

    if (const auto* events = names->m_events; events != nullptr) {
      if (id <= 0 || !events->is_array() || static_cast<std::size_t>(id) >= events->size()) {
        return std::string{INVALID_DATA_NAME};
      }

      return eventLabel(events->at(static_cast<std::size_t>(id)));
    }
  }

  const auto* map = !mapInfos ? nullptr : mapInfos->currentMap();
  const auto* object = map != nullptr ? map->event(id) : nullptr;
  return object != nullptr ? object->name() : std::string{INVALID_DATA_NAME};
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
  enqueue(std::make_shared<MapInfosSerializer>(rpgm::files::projectRelative(rpgm::files::MAP_INFOS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    mapInfos = std::dynamic_pointer_cast<MapInfosSerializer>(serializer)->data();
    mapInfos->buildTree(true);
    mapInfos->connectSignals();
    emit_signal(mapInfosLoaded());
    RPGM_INFO("MapInfo definitions loaded");
  });

  RPGM_INFO("Queue Actor definitions for load...");
  enqueue(std::make_shared<ActorsSerializer>(rpgm::files::projectRelative(rpgm::files::ACTORS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    actors = std::dynamic_pointer_cast<ActorsSerializer>(serializer)->data();
    emit_signal(actorsLoaded());
    RPGM_INFO("Actor definitions loaded");
  });

  RPGM_INFO("Queue Class definitions for load...");
  enqueue(std::make_shared<ClassesSerializer>(rpgm::files::projectRelative(rpgm::files::CLASSES)), [this](const std::shared_ptr<ISerializable>& serializer) {
    classes = std::dynamic_pointer_cast<ClassesSerializer>(serializer)->data();
    emit_signal(classesLoaded());
    RPGM_INFO("Class definitions loaded");
  });

  RPGM_INFO("Queue Skill definitions for load...");
  enqueue(std::make_shared<SkillsSerializer>(rpgm::files::projectRelative(rpgm::files::SKILLS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    skills = std::dynamic_pointer_cast<SkillsSerializer>(serializer)->data();
    emit_signal(skillsLoaded());
    RPGM_INFO("Skill definitions loaded");
  });

  RPGM_INFO("Queue Item definitions for load...");
  enqueue(std::make_shared<ItemsSerializer>(rpgm::files::projectRelative(rpgm::files::ITEMS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    items = std::dynamic_pointer_cast<ItemsSerializer>(serializer)->data();
    emit_signal(itemsLoaded());
    RPGM_INFO("Item definitions loaded");
  });

  RPGM_INFO("Queue Weapon definitions for load...");
  enqueue(std::make_shared<WeaponsSerializer>(rpgm::files::projectRelative(rpgm::files::WEAPONS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    weapons = std::dynamic_pointer_cast<WeaponsSerializer>(serializer)->data();
    emit_signal(weaponsLoaded());
    RPGM_INFO("Weapon definitions loaded");
  });

  RPGM_INFO("Queue Armor definitions for load...");
  enqueue(std::make_shared<ArmorsSerializer>(rpgm::files::projectRelative(rpgm::files::ARMORS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    armors = std::dynamic_pointer_cast<ArmorsSerializer>(serializer)->data();
    emit_signal(armorsLoaded());
    RPGM_INFO("Armor definitions loaded");
  });

  RPGM_INFO("Queue Enemy definitions for load...");
  enqueue(std::make_shared<EnemiesSerializer>(rpgm::files::projectRelative(rpgm::files::ENEMIES)), [this](const std::shared_ptr<ISerializable>& serializer) {
    enemies = std::dynamic_pointer_cast<EnemiesSerializer>(serializer)->data();
    emit_signal(enemiesLoaded());
    RPGM_INFO("Enemy definitions loaded");
  });

  RPGM_INFO("Queue Troop definitions for load...");
  enqueue(std::make_shared<TroopsSerializer>(rpgm::files::projectRelative(rpgm::files::TROOPS)), [this](const std::shared_ptr<ISerializable>& serializer) {
    troops = std::dynamic_pointer_cast<TroopsSerializer>(serializer)->data();
    emit_signal(troopsLoaded());
    RPGM_INFO("Troop definitions loaded");
  });

  RPGM_INFO("Queue State definitions for load...");
  enqueue(std::make_shared<StatesSerializer>(rpgm::files::projectRelative(rpgm::files::STATES)), [this](const std::shared_ptr<ISerializable>& serializer) {
    states = std::dynamic_pointer_cast<StatesSerializer>(serializer)->data();
    emit_signal(statesLoaded());
    RPGM_INFO("State definitions loaded");
  });

  if (m_references) {
    // Event commands need names, never animation frames, terrain flags or
    // nested command lists. Keep these indexes out of the editable collections.
    const auto enqueueNames = [this](std::string_view file, auto ready) {
      const auto path = rpgm::files::projectRelative(file);
      FileQueue::instance().enqueueRecordNames(path, std::move(ready), documents ? documents->find(basePath / path) : nullptr);
    };

    enqueueNames(rpgm::files::ANIMATIONS, [this](auto names) {
      m_references->animations = std::move(names);
    });

    if (!rpgm::indexRecordNames(tilesetsIndex, m_references->tilesets)) {
      enqueueNames(rpgm::files::TILESETS, [this](auto names) {
        m_references->tilesets = std::move(names);
      });
    }

    if (!rpgm::indexRecordNames(eventsIndex, m_references->commonEvents)) {
      enqueueNames(rpgm::files::COMMON_EVENTS, [this](auto names) {
        m_references->commonEvents = std::move(names);
      });
    }
  } else {
    RPGM_INFO("Queue Animation definitions for load...");
    enqueue(std::make_shared<AnimationsSerializer>(rpgm::files::projectRelative(rpgm::files::ANIMATIONS)), [this](const std::shared_ptr<ISerializable>& serializer) {
      animations = std::dynamic_pointer_cast<AnimationsSerializer>(serializer)->data();
      emit_signal(animationsLoaded());
      RPGM_INFO("Animation definitions loaded");
    });

    RPGM_INFO("Queue Tileset definitions for load...");
    enqueue(std::make_shared<TilesetsSerializer>(rpgm::files::projectRelative(rpgm::files::TILESETS)), [this](const std::shared_ptr<ISerializable>& serializer) {
      tilesets = std::dynamic_pointer_cast<TilesetsSerializer>(serializer)->data();
      emit_signal(tilesetsLoaded());
      RPGM_INFO("Tileset definitions loaded");
    });

    RPGM_INFO("Queue CommonEvent definitions for load...");
    enqueue(std::make_shared<CommonEventsSerializer>(rpgm::files::projectRelative(rpgm::files::COMMON_EVENTS)), [this](const std::shared_ptr<ISerializable>& serializer) {
      commonEvents = std::dynamic_pointer_cast<CommonEventsSerializer>(serializer)->data();
      emit_signal(commonEventsLoaded());
      RPGM_INFO("CommonEvent definitions loaded");
    });
  }

  RPGM_INFO("Queue System definitions for load...");
  enqueue(std::make_shared<SystemSerializer>(rpgm::files::projectRelative(rpgm::files::SYSTEM)), [this](const std::shared_ptr<ISerializable>& serializer) {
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
  if (m_constantsFile.read(basePath / "data/Constants.json", m_constantsSource) && rpgm::validConstants(m_constantsSource)) {
    gameConstants = m_constantsSource.get<GameConstants>();
  } else {
    RPGM_WARN("Invalid game constants");
  }

  emit_signal(gameConstantsLoaded());
  templates = readExtension<Templates>(basePath / "data/Templates.json", "templates", rpgm::validTemplate);
  if (!templates) {
    RPGM_WARN("Invalid templates");
  }

  emit_signal(templatesLoaded());
  docs = readExtension<Docs>(basePath / "oreconfig/Documentation.json", "docs", rpgm::validTopic);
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

  FileQueue::instance().enqueue(std::make_shared<CommonEventsSerializer>(*commonEvents, rpgm::files::projectRelative(rpgm::files::COMMON_EVENTS)),
                                [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
                                  commonEvents->markSaved(savedAt);
                                  emit_signal(databaseModified());
                                  RPGM_INFO("CommonEvents saved");
                                });

  FileQueue::instance().enqueue(std::make_shared<SystemSerializer>(*system, rpgm::files::projectRelative(rpgm::files::SYSTEM)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    system->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("System saved");
  });

  FileQueue::instance().enqueue(std::make_shared<MapInfosSerializer>(*mapInfos, rpgm::files::projectRelative(rpgm::files::MAP_INFOS)),
                                [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
                                  mapInfos->markSaved(savedAt);
                                  emit_signal(databaseModified());
                                  RPGM_INFO("MapInfos saved");
                                });

  FileQueue::instance().enqueue(std::make_shared<ActorsSerializer>(*actors, rpgm::files::projectRelative(rpgm::files::ACTORS)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    actors->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Actors saved");
  });

  FileQueue::instance().enqueue(std::make_shared<ClassesSerializer>(*classes, rpgm::files::projectRelative(rpgm::files::CLASSES)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    classes->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Classes saved");
  });

  FileQueue::instance().enqueue(std::make_shared<SkillsSerializer>(*skills, rpgm::files::projectRelative(rpgm::files::SKILLS)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    skills->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Skills saved");
  });

  FileQueue::instance().enqueue(std::make_shared<ItemsSerializer>(*items, rpgm::files::projectRelative(rpgm::files::ITEMS)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    items->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Items saved");
  });

  FileQueue::instance().enqueue(std::make_shared<WeaponsSerializer>(*weapons, rpgm::files::projectRelative(rpgm::files::WEAPONS)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    weapons->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Weapons saved");
  });

  FileQueue::instance().enqueue(std::make_shared<ArmorsSerializer>(*armors, rpgm::files::projectRelative(rpgm::files::ARMORS)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    armors->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Armors saved");
  });

  FileQueue::instance().enqueue(std::make_shared<EnemiesSerializer>(*enemies, rpgm::files::projectRelative(rpgm::files::ENEMIES)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    enemies->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Enemies saved");
  });

  FileQueue::instance().enqueue(std::make_shared<TroopsSerializer>(*troops, rpgm::files::projectRelative(rpgm::files::TROOPS)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    troops->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("Troops saved");
  });

  FileQueue::instance().enqueue(std::make_shared<StatesSerializer>(*states, rpgm::files::projectRelative(rpgm::files::STATES)), [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
    states->markSaved(savedAt);
    emit_signal(databaseModified());
    RPGM_INFO("States saved");
  });

  FileQueue::instance().enqueue(std::make_shared<AnimationsSerializer>(*animations, rpgm::files::projectRelative(rpgm::files::ANIMATIONS)),
                                [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
                                  animations->markSaved(savedAt);
                                  emit_signal(databaseModified());
                                  RPGM_INFO("Animations saved");
                                });

  FileQueue::instance().enqueue(std::make_shared<TilesetsSerializer>(*tilesets, rpgm::files::projectRelative(rpgm::files::TILESETS)),
                                [this, savedAt](const std::shared_ptr<ISerializable>& serializer) {
                                  tilesets->markSaved(savedAt);
                                  emit_signal(databaseModified());
                                  RPGM_INFO("Tilesets saved");
                                });

  if (!plugins || !plugins->serialize(basePath / "js/plugins.js")) {
    RPGM_WARN("Could not save js/plugins.js");
  }

  if (gameConstants && rpgm::projectExtensionsEnabled(basePath)) {
    auto constants = m_constantsSource;
    if (!constants.is_object()) {
      constants = ExtensionJson::object();
    }

    constants.update(ExtensionJson(*gameConstants));
    if (!m_constantsFile.write(basePath / "data/Constants.json", constants)) {
      RPGM_WARN("Could not save game constants");
    } else if (gameConstants->generateJS && !gameConstants->generateConstantsJS(basePath / "js/Constants.js")) {
      RPGM_WARN("Could not save Constants.js");
    }
  }

  for (const auto& map : mapInfos->mapInfos()) {
    if (!map) {
      continue;
    }

    if (map->isMapModified()) {
      FileQueue::instance().enqueue(std::make_shared<MapSerializer>(map->map()->clone(), map->id(), rpgm::files::projectRelative(rpgm::files::mapName(map->id()))),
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

  // The views can refer to the previous System.
  const std::string title(gameTitle);
  const std::string language(locale);
  commonEvents.emplace();
  system.emplace();
  system->setGameTitle(title);
  system->setLocale(language);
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
