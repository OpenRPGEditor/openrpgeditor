#include "Database/DatabaseSave.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DocumentSource.hpp"
#include "Utils/AtomicFile.hpp"

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>

namespace {
namespace fs = std::filesystem;

int checkBatch(const fs::path& directory) {
  const auto actors = directory / "Actors.json";
  const auto items = directory / "Items.json";
  const auto extension = directory / "Constants.json";
  std::ofstream(actors) << "[1]";
  std::ofstream(items) << "[2]";
  Database database(directory.string(), "", "", false, Database::Purpose::CommandFormatting);
  database.documents = std::make_shared<rpgm::DatabaseDocuments>(directory);
  const auto original = database.documents->open(items);
  if (!original) {
    return 1;
  }

  std::string published;
  const auto accept = [&](const std::string& bytes) {
    published += bytes;
  };
  {
    rpgm::DatabaseSave batch;
    if (!batch.stage(actors, "[1]", "[3]", accept) || !batch.stage(items, "[2]", "[4]", accept)) {
      return 2;
    }

    std::ofstream(items) << "[5]";
    if (batch.commit() || batch.failedFile() != items || !published.empty() || !rpgm::matchesSource(actors, "[1]") || !rpgm::matchesSource(items, "[5]")) {
      return 3;
    }
  }

  // A newer cached version is also a conflict, even if the disk version was restored.
  database.documents->publish(items, rpgm::DatabaseDocuments::read(items));
  std::ofstream(items) << "[2]";
  {
    rpgm::DatabaseSave batch;
    if (!batch.stage(actors, "[1]", "[3]", accept) || !batch.stage(items, "[2]", "[4]", accept) || batch.commit() || batch.failedFile() != items || !rpgm::matchesSource(actors, "[1]")) {
      return 4;
    }
  }

  {
    rpgm::DatabaseSave batch;
    if (!batch.stage(actors, "[1]", "[3]", accept) || batch.stage(directory / "." / "Actors.json", "[1]", "[4]") || batch.commit()) {
      return 5;
    }
  }

  {
    rpgm::DatabaseSave batch;
    if (!batch.stage(actors, "[1]", "[3]", accept) || !batch.stage(extension, std::nullopt, "{}")) {
      return 6;
    }

    std::ofstream(extension) << "[]";
    if (batch.commit() || batch.failedFile() != extension || !published.empty() || !rpgm::matchesSource(actors, "[1]") || !rpgm::matchesSource(extension, "[]")) {
      return 7;
    }
  }

  database.documents->publish(items, original);
  std::ofstream(items) << "[ 2 ]";
  rpgm::DatabaseSave batch;
  if (!batch.stage(actors, "[1]", "[3]", accept) || !batch.stage(items, "[ 2 ]", "[4]", accept, original) || !batch.stage(directory / "New.json", std::nullopt, "{}") || !batch.commit()) {
    return 8;
  }

  if (batch.commit() || published != "[3][4]" || !rpgm::matchesSource(actors, "[3]") || !rpgm::matchesSource(items, "[4]") || !rpgm::matchesSource(directory / "New.json", "{}")) {
    return 9;
  }

  return rpgm::findPendingSaves(directory).empty() ? 0 : 10;
}
} // namespace

int main() {
  const auto directory = fs::current_path() / "database-save-fixture";
  std::error_code error;
  if (!fs::create_directory(directory, error)) {
    return 11;
  }

  const int result = checkBatch(directory);
  fs::remove_all(directory, error);
  return result;
}
