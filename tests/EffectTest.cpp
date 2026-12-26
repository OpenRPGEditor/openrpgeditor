#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/DatabaseRecord.hpp"
#include "Editor/Graphics/EffectAnimation.hpp"
#include <chrono>
#include <cmath>
#include <Effekseer/Effekseer.Effect.h>
#include <Effekseer/Effekseer.Manager.h>
#include <fstream>
#include <memory>
#include <numbers>
#include <string>
#include <system_error>

#include <filesystem>

int main(int argc, char** argv) {
  std::error_code error;
  const auto scratch = std::filesystem::temp_directory_path(error);
  if (error) {
    return 4;
  }

  const auto root = scratch / ("ore-effect-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!std::filesystem::create_directory(root, error)) {
    return 4;
  }

  std::filesystem::create_directories(root / "data", error);
  if (error) {
    return 4;
  }

  std::filesystem::create_directories(root / "effects", error);
  if (error) {
    return 4;
  }

  if (!std::ofstream(root / "effects" / "Hit.efkefc")) {
    return 4;
  }

  std::ofstream(root / rpgm::files::projectRelative(rpgm::files::ANIMATIONS)) << R"([null,
    {"effectName":"Hit","scale":50,"speed":150,"rotation":{"y":90},"offsetX":24,"offsetY":-3},
    {"effectName":"../effects/Hit"}, {"effectName":"Hit"}, {"effectName":false},
    {"effectName":"Missing"}, {"effectName":"Hit","speed":0}])";
  editor::EffectAnimation animation;
  for (const auto id : {-1, 0, 2, 4, 5, 6, 7}) {
    if (animation.load(root, id)) {
      return 5;
    }
  }

  if (!animation.load(root, 1) || animation.speed != 1.5F || animation.scale != .5F || animation.offsetX != 24 || animation.offsetY != -3 ||
      std::abs(animation.y - (std::numbers::pi_v<float> / 2)) > .00001F) {
    return 6;
  }

  if (!animation.load(root, 3) || animation.speed != 1 || animation.scale != 1 || animation.offsetX != 0 || animation.y != 0) {
    return 7;
  }

  {
    const auto directory = root / "data";
    const auto file = rpgm::files::dataFile(directory, rpgm::files::ANIMATIONS);
    Database database(directory.string(), "", "", false, Database::Purpose::CommandFormatting);
    database.documents = std::make_shared<rpgm::DatabaseDocuments>(directory);
    auto original = database.documents->open(file);
    const auto first = rpgm::databaseRecord(file, 1);
    if (!original || !first || first.get() != &original->value().at(1)) {
      return 10;
    }

    original.reset();
    std::ofstream(file) << R"([null,{"id":42,"effectName":"Missing"},null,17])";
    if (!animation.load(root, 1) || animation.name != "Hit") {
      return 11;
    }

    database.documents->publish(file, rpgm::DatabaseDocuments::read(file));
    const auto next = rpgm::databaseRecord(file, 1);
    if (!next || next->at("id") != 42 || first->at("effectName") != "Hit" || animation.load(root, 1)) {
      return 12;
    }

    for (const int slot : {-1, 0, 2, 3, 4}) {
      if (rpgm::databaseRecord(file, slot)) {
        return 13;
      }
    }
  }

  std::filesystem::remove_all(root, error);
  if (error) {
    return 4;
  }

  const auto manager = Effekseer::Manager::Create(1024);
  if (!manager) {
    return 1;
  }

  for (int i = 1; i < argc; ++i) {
    const auto path = std::filesystem::path(argv[i]).u16string();
    const auto effect = Effekseer::Effect::Create(manager, path.c_str());
    if (!effect) {
      return 2;
    }

    const auto handle = manager->Play(effect, 0, 0, 0);
    if (handle < 0) {
      return 3;
    }

    manager->Update();
    manager->StopEffect(handle);
    manager->Update();
  }

  return 0;
}
