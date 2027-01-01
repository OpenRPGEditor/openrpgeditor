#include "Database/Serializable/FileQueue.hpp"
#include "AnimationRoundTrip.hpp"
#include "CollectionChanges.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/TrackedVector.hpp"
#include "SystemRoundTrip.hpp"
#include "Utils/AtomicFile.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <semaphore>
#include <string>
#include <string_view>
#include <thread>

namespace {
using std::chrono_literals::operator""ms;
using std::chrono_literals::operator""s;
namespace fs = std::filesystem;
using Operation = ISerializable::Operation;

class Sample final : public ISerializable {
public:
  explicit Sample(std::string_view name, Operation op = Operation::Read)
  : ISerializable(name, op) {}

  void deserialize(std::ifstream& input) override {
    worker = std::this_thread::get_id();
    if (onRead) {
      onRead();
    }

    input >> value;
    values.push_back(value);
    if (value < 0) {
      input.setstate(std::ios::failbit);
    }
  }

  void serialize(std::ofstream& output) const override {
    output << value;
    if (value < 0) {
      output.setstate(std::ios::failbit);
    }
  }

  int value{};
  TrackedVector<int> values;
  std::thread::id worker;
  std::function<void()> onRead;
};

bool awaitResult(FileQueue& queue) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!queue.snapshot().ready) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }

    std::this_thread::sleep_for(1ms);
  }

  return true;
}

int read(const fs::path& path) {
  std::ifstream input(path);
  int result = -1;
  input >> result;
  return result;
}

bool checkReferenceLabels() {
  constexpr std::string_view field = "Flame / 発火";
  constexpr auto label = field.substr(0, 5);
  if (Database::nameOrId(label, 7) != "Flame" || Database::nameAndId(label, 7) != "#0007 Flame") {
    return false;
  }

  const std::string embedded("A\0B", 3);
  if (Database::nameOrId(embedded, 12) != embedded || Database::nameAndId(embedded, 12, 3) != "#012 " + embedded) {
    return false;
  }

  return Database::nameOrId({}, 7) == "#0007" && Database::nameAndId({}, 12345, 3) == "#12345";
}

bool checkNames(const fs::path& root) {
  const auto path = root / "records.json";
  const auto owner = std::this_thread::get_id();
  FileQueue queue;
  queue.setBasepath(root.string());
  rpgm::RecordNames names;
  int published = 0;
  const auto collect = [&](rpgm::RecordNames records) {
    ++published;
    if (std::this_thread::get_id() == owner) {
      names = std::move(records);
    }
  };

  std::ofstream(path) << R"([null,{"id":30,"list":[{"id":99,"name":"child"}],"name":"日本語"},null,{"id":30,"name":"duplicate"},{"id":7}])";
  if (!queue.enqueueRecordNames("records.json", collect) || queue.enqueueRecordNames("records.json", collect) || !awaitResult(queue) || published) {
    return false;
  }

  queue.wait();
  if (published != 1 || names != rpgm::RecordNames{{30, "日本語"}, {7, ""}} || queue.snapshot().failed) {
    return false;
  }

  queue.enqueueRecordNames("records.json", collect);
  queue.reset();
  if (published != 1 || queue.hasTasks()) {
    return false;
  }

  // A malformed resident document must not fall back to the valid file on disk.
  const auto invalid = nlohmann::ordered_json::array({nullptr, {{"id", 30}, {"name", 42}}});
  queue.enqueueRecordNames("records.json", collect, std::make_shared<rpgm::JsonTransaction>(invalid, invalid.dump()));
  queue.wait();
  if (published != 1 || queue.snapshot().failed != 1) {
    return false;
  }

  queue.reset();
  for (const auto* broken : {"{}", "[null,12]", R"([{"id":"oops"}])", R"([{"name":42}])", R"([{"name":"first"},{"list":[1,]}])", "[] true"}) {
    std::ofstream(path) << broken;
    queue.enqueueRecordNames("records.json", collect);
    queue.wait();
  }

  std::ofstream(path, std::ios::binary) << "[]" << '\0' << "[]";
  queue.enqueueRecordNames("records.json", collect);
  queue.wait();
  return published == 1 && queue.snapshot().failed == 7;
}

bool checkDatabaseFields() {
  using Json = nlohmann::ordered_json;
  const auto actor = Json{{"note", "<portrait:旅人>\nSecond line"}}.get<Actor>();
  if (actor.note() != "<portrait:旅人>\nSecond line" || Json(actor).value("note", "") != actor.note()) {
    return false;
  }

  const auto skill = Json{{"requiredWtypeId1", 3}, {"requiredWtypeId2", 7}}.get<Skill>();
  const Json savedSkill = skill;
  if (skill.requiredWtypeId1() != 3 || skill.requiredWtypeId2() != 7 || savedSkill.value("requiredWtypeId1", 0) != 3 || savedSkill.value("requiredWtypeId2", 0) != 7) {
    return false;
  }

  const auto state = Json{{"removeByDamage", true}, {"releaseByDamage", false}}.get<State>();
  const Json savedState = state;
  return state.removeByDamage() && savedState.value("removeByDamage", false) && !savedState.value("releaseByDamage", true);
}

bool checkCommandReferences(const fs::path& root) {
  if (!checkDatabaseFields()) {
    return false;
  }

  const auto data = root / "data";
  std::error_code error;
  fs::create_directories(data, error);
  if (error) {
    return false;
  }

  for (const auto* file : {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "Troops", "States", "MapInfos"}) {
    std::ofstream(data / (std::string(file) + ".json")) << "[null]";
  }

  std::ofstream(data / "System.json") << "{}";
  std::ofstream(data / "Animations.json") << R"([null,{"id":7,"name":"Flame","frames":[]}])";
  std::ofstream(data / "Tilesets.json") << R"([null,{"id":20,"name":"Town","flags":[4,9]}])";
  std::ofstream(data / "CommonEvents.json") << R"([null,{"id":33,"name":"Start","list":[{"code":0,"indent":0,"parameters":[]}]}])";
  auto& files = FileQueue::instance();
  files.setBasepath(root.string());
  for (auto purpose : {Database::Purpose::CommandFormatting, Database::Purpose::Project}) {
    Database db(root.string(), "Game.rpgproject", "1.6", false, purpose);
    db.load();
    files.wait();
    if (files.snapshot().failed || files.snapshot().completed != 14 || db.animationName(7) != "Flame" || db.tilesetName(20) != "Town" || db.commonEventName(33) != "Start" ||
        db.commonEventName(1) != Database::INVALID_DATA_NAME) {
      return false;
    }

    if (purpose == Database::Purpose::CommandFormatting) {
      const auto* names = db.commandReferences();
      if (names == nullptr || !names->animations.contains(7) || !names->tilesets.contains(20) || !names->commonEvents.contains(33)) {
        return false;
      }

      if (db.animations || db.tilesets || db.commonEvents) {
        return false;
      }

      db.serializeProject();
      if (files.hasTasks() || files.snapshot().total != 14) {
        return false;
      }
    } else if (!db.animations || !db.tilesets || !db.commonEvents || db.tilesets->tileset(20)->flags().size() != 2) {
      return false;
    }
  }

  {
    Database db(root.string(), "Game.rpgproject", "1.6", false, Database::Purpose::CommandFormatting);
    db.documents = std::make_shared<rpgm::DatabaseDocuments>(data);
    const auto publish = [&](std::string_view file, int id, std::string_view name) {
      using Json = nlohmann::ordered_json;
      const auto rows = Json::array({nullptr, {{"id", id}, {"name", name}}, {{"id", id}, {"name", "Duplicate"}}});
      db.documents->publish(rpgm::files::dataFile(data, file), std::make_shared<rpgm::JsonTransaction>(rows, rows.dump()));
    };

    publish(rpgm::files::ANIMATIONS, 7, "Resident flame");
    publish(rpgm::files::TILESETS, 20, "Resident town");
    publish(rpgm::files::COMMON_EVENTS, 33, "Resident start");
    db.load();
    files.wait();
    if (files.snapshot().failed != 0 || db.animationName(7) != "Resident flame" || db.tilesetName(20) != "Resident town" || db.commonEventName(33) != "Resident start") {
      return false;
    }
  }

  return true;
}

bool checkResidentMaps(const fs::path& root) {
  auto& files = FileQueue::instance();
  files.reset();
  files.setBasepath(root.string());
  const auto path = root / "data/Map001.json";
  std::ofstream(path) << R"({"width":2,"height":1,"data":[0,0,0,0,0,0,0,0,0,0,0,0],"events":[null]})";
  MapInfo first;
  first.setId(1);
  auto* loaded = first.map(true);
  if (!loaded || loaded->width() != 2 || first.map() != loaded) {
    return false;
  }

  MapInfos index;
  index.mapInfos()[0].emplace();
  index.mapInfos().emplace_back().emplace().setId(1);
  index.loadAllMaps();
  index.mapInfos().reserve(200);
  auto* pending = index.map(1);
  if (!pending || !pending->map(true) || files.snapshot().total != 1) {
    return false;
  }

  auto* resident = pending->map();
  std::ofstream(path) << "invalid";
  index.loadAllMaps();
  if (!resident || resident->width() != 2 || pending->map(true) != resident || files.hasTasks()) {
    return false;
  }

  MapInfo empty;
  first = empty;
  return !first.mapLoaded() && !empty.map(true);
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2 && argc != 3) {
    return 1;
  }

  const fs::path root(argv[1]);
  const auto destination = root / "first";
  std::error_code error;
  fs::create_directories(root / "other", error);
  if (error) {
    return 2;
  }

  const auto file = root / "transaction.json";
  rpgm::JsonTransaction snapshot;
  const auto array = [](const auto& rows) {
    return rows.is_array();
  };

  std::ofstream(file) << "[1]";
  if (!snapshot.read(file, array)) {
    return 90;
  }

  for (const auto* bad : {"[2,", "[3] trailing", "{}", ""}) {
    std::ofstream(file) << bad;
    if (snapshot.read(file, array) || snapshot.value() != nlohmann::ordered_json::array({1})) {
      return 91;
    }
  }

  if (snapshot.takeSource() != "[1]") {
    return 92;
  }

  if (argc == 3) {
    const std::string_view mode(argv[2]);
    if (mode == "--interrupt") {
      std::ofstream(destination) << 1;
      FileQueue interrupted;
      interrupted.setBasepath(root.string());
      auto write = std::make_shared<Sample>("first", Operation::Write);
      write->value = 42;
      if (!interrupted.enqueue(write, {}) || !awaitResult(interrupted) || read(destination) != 1) {
        return 22;
      }

      // Model a process exit after the staging file is complete but before
      // the owner can replace the destination or run any destructors.
      std::_Exit(0);
    }

    if (mode != "--recover" || read(destination) != 1) {
      return 23;
    }

    const auto saves = rpgm::findPendingSaves(root);
    if (saves.size() != 1 || !rpgm::recoverSave(saves.front()) || read(destination) != 42) {
      return 24;
    }

    return rpgm::findPendingSaves(root).empty() ? 0 : 25;
  }

  std::ofstream(destination) << 1;
  if (!checkReferenceLabels()) {
    return 96;
  }

  if (!checkNames(root)) {
    return 26;
  }

  if (!checkCommandReferences(root)) {
    return 27;
  }

  if (!checkSystemRoundTrip(root)) {
    return 94;
  }

  if (!animationRoundTrip(root)) {
    return 95;
  }

  if (!collectionChanges()) {
    return 93;
  }

  if (!checkResidentMaps(root)) {
    return 28;
  }

  std::ofstream(root / "second") << 2;
  std::ofstream(root / "other" / "second") << 3;
  std::ofstream(root / "invalid") << -1;
  FileQueue queue;
  const auto owner = std::this_thread::get_id();
  const auto first = std::make_shared<Sample>("first");
  const auto second = std::make_shared<Sample>("second");
  if (queue.enqueue(first, {}) || queue.enqueue(nullptr, {})) {
    return 3;
  }

  queue.setBasepath(root.string());

  // Pause the first worker. A later read may finish first, but the callback
  // must wait for its predecessor and run on the owner thread.
  std::binary_semaphore release(0);
  std::binary_semaphore started(0);
  std::binary_semaphore concurrent(0);
  first->onRead = [&] {
    started.release();
    release.try_acquire_for(5s);
  };

  second->onRead = [&] {
    concurrent.release();
  };

  std::vector<int> seen;
  const auto collect = [&](const std::shared_ptr<ISerializable>& data) {
    auto sample = std::static_pointer_cast<Sample>(data);
    seen.push_back(std::this_thread::get_id() == owner ? sample->value : -1);
  };

  if (!queue.enqueue(first, collect) || !started.try_acquire_for(5s) || !queue.enqueue(second, collect) || !concurrent.try_acquire_for(5s)) {
    return 4;
  }

  queue.setBasepath((root / "other").string());
  queue.proc();
  const auto pending = queue.snapshot();
  if (!seen.empty() || pending.completed || pending.total != 2 || pending.path != "first" || !queue.hasTask("first") || !queue.hasTask("second")) {
    return 5;
  }

  queue.setBasepath(root.string());
  if (queue.enqueue(first, collect)) {
    return 6;
  }

  release.release();
  queue.wait();
  if (seen != std::vector<int>{1, 2} || first->worker == owner || second->worker == owner || first->worker == second->worker || first->values.is_dirty() || queue.progress() != 100.f) {
    return 7;
  }

  queue.reset();
  first->onRead = {};
  second->onRead = {};
  seen.clear();
  if (!queue.enqueue(first, collect, true) || first->worker != owner || seen != std::vector<int>{1} || queue.hasTasks()) {
    return 8;
  }

  // A failed read counts towards progress and never publishes a partial object.
  if (!queue.enqueue(std::make_shared<Sample>("missing"), collect) || !queue.enqueue(std::make_shared<Sample>("invalid"), collect)) {
    return 9;
  }

  queue.wait();
  if (queue.snapshot().failed != 2 || queue.progress() != 100.f || seen.size() != 1) {
    return 10;
  }

  queue.reset();

  // A write becomes visible only after publication. A cancelled or failed
  // replacement must leave the original intact and release the recovery record.
  const auto write = std::make_shared<Sample>("first", Operation::Write);
  write->value = 10;
  seen.clear();
  if (!queue.enqueue(write, collect) || !awaitResult(queue) || read(destination) != 1) {
    return 11;
  }

  queue.reset();
  if (queue.hasTasks() || queue.totalTasks() || queue.progress() != 0 || !seen.empty() || read(destination) != 1 || !rpgm::findPendingSaves(root).empty()) {
    return 12;
  }

  write->value = -1;
  if (!queue.enqueue(write, collect)) {
    return 13;
  }

  queue.wait();
  if (queue.snapshot().failed != 1 || read(destination) != 1 || !seen.empty()) {
    return 14;
  }

  queue.reset();
  write->value = 7;
  if (!queue.enqueue(write, collect) || !queue.enqueue(first, collect) || !awaitResult(queue) || queue.operationType() != Operation::Write) {
    return 15;
  }

  queue.proc();
  if (queue.progress() != 50.f || queue.currentTaskNumber() != 2 || queue.operationType() != Operation::Read) {
    return 16;
  }

  queue.wait();
  if (seen != std::vector<int>{7, 7} || read(destination) != 7) {
    return 17;
  }

  // Cancellation from a callback removes all remaining work including writes.
  queue.reset();
  seen.clear();
  write->value = 9;
  queue.enqueue(first, [&](auto data) {
    collect(data);
    queue.reset();
    queue.enqueue(second, collect);
  });

  queue.enqueue(write, collect);
  queue.wait();
  if (seen != std::vector<int>{7, 2} || queue.totalTasks() != 1 || read(destination) != 7) {
    return 18;
  }

  std::atomic_bool invalidProgress{};
  std::jthread monitor([&](std::stop_token stop) {
    while (!stop.stop_requested()) {
      auto state = queue.snapshot();
      if (state.failed > state.completed || state.completed > state.total || state.completed < 0) {
        invalidProgress = true;
      }

      std::this_thread::yield();
    }
  });

  for (int i = 0; i < 200; ++i) {
    queue.reset();
    seen.clear();
    std::jthread producer([&] {
      queue.enqueue(first, collect);
    });

    queue.enqueue(second, collect);
    producer.join();
    if (i % 2) {
      queue.reset();
    }

    queue.wait();
    if (seen.size() != (i % 2 ? 0 : 2)) {
      return 19;
    }
  }

  monitor.request_stop();
  monitor.join();
  if (invalidProgress) {
    return 20;
  }

  seen.clear();
  for (int i = 0; i < 16; ++i) {
    FileQueue shortLived;
    shortLived.setBasepath(root.string());
    shortLived.enqueue(first, collect);
    shortLived.enqueue(write, collect);
  }

  return seen.empty() && read(destination) == 7 ? 0 : 21;
}
