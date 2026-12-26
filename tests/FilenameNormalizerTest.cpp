#include "Editor/Project/FilenameNormalizer.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <system_error>

int main() {
  namespace fs = std::filesystem;
  using editor::FilenameNormalizer;
  using Kind = FilenameNormalizer::Kind;

  std::error_code error;
  const auto root = fs::temp_directory_path(error) / std::format("ore-case-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (error || !fs::create_directories(root / "People/Party", error)) {
    return 1;
  }

  const auto expected = FilenameNormalizer::path("People/Party/!$勇者.v2.PNG");
  std::ofstream(root / expected) << "fixture";
  const auto actual = FilenameNormalizer::asset(root, "people\\PARTY\\!$勇者.v2", ".png");
  const auto key = FilenameNormalizer::text(actual);
  std::println("Resolved {}", key);
  int result = 0;
  if (actual != expected || key != "People/Party/!$勇者.v2.PNG" || FilenameNormalizer::resolve(root, "People/./PARTY", Kind::Directory) != "People/Party") {
    result = 2;
  }

  for (const auto* invalid : {"", "../People", "People/..", "People/Party", "/People", "People/Missing", "People/Party/.", "C:bad", "People/*", "People/Party/!$勇者.v2.PNG:stream"}) {
    if (!FilenameNormalizer::resolve(root, invalid).empty()) {
      result = 3;
    }
  }

  std::ofstream(root / "WorldMap (Paper) .png") << "parallax";
  std::ofstream(root / "Hero.png") << "picker";
  if (FilenameNormalizer::asset(root, "WorldMap (Paper) ", ".png") != "WorldMap (Paper) .png" || FilenameNormalizer::asset(root, "Hero.png", ".png") != "Hero.png") {
    result = 9;
  }

  std::ofstream(root / "Hero.png.png") << "actor";
  std::ofstream(root / "Hero..png") << "trailing period";
  if (FilenameNormalizer::asset(root, "Hero.png", ".png") != "Hero.png.png" || FilenameNormalizer::asset(root, "Hero.", ".png") != "Hero..png" ||
      !FilenameNormalizer::asset(root, "../Hero", ".png").empty()) {
    result = 10;
  }

  std::ofstream(root / "Item.json") << "one";
  if (FilenameNormalizer::resolve(root, "ITEM.JSON") != "Item.json") {
    result = 4;
  }

  if (!fs::exists(root / "item.json", error)) {
    std::ofstream(root / "item.json") << "two";
    if (FilenameNormalizer::renameCase(root, "item.json", "Item.json") || !FilenameNormalizer::resolve(root, "ITEM.json").empty() || FilenameNormalizer::resolve(root, "item.json") != "item.json") {
      result = 5;
    }
  }

  if (!FilenameNormalizer::renameCase(root, key, "People/Party/!$勇者.v2.png") || FilenameNormalizer::renameCase(root, "People/Party/!$勇者.v2.png", "People/Party/different.png")) {
    result = 8;
  }

  fs::create_directory_symlink(root / "People", root / "redirect", error);
  if (!error && !FilenameNormalizer::resolve(root, "redirect/Party", Kind::Directory).empty()) {
    result = 6;
  }

  fs::remove_all(root, error);
  return error ? 7 : result;
}
