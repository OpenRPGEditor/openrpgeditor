#include "Editor/Project/ProjectFonts.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>

#define CHECK(expr)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(expr)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "Line %d failed %s\n", __LINE__, #expr);                                                                                                                                    \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

struct Scratch {
  fs::path folder;

  ~Scratch() {
    std::error_code ec;
    fs::remove_all(folder, ec);
  }
};
} // namespace

int main(int argc, char** argv) {
  using editor::ProjectFonts;
  CHECK(argc >= 2);
  glacier::FontManager fonts;
  const auto original = fonts.fallbackFamilies();
  const auto normal = fonts.defaultFont();
  CHECK(normal.family == "Noto Sans");
  int warnings = 0;
  glacier::DiagnosticBag diagnostics([&](const glacier::Diagnostic& entry) {
    if (entry.severity == glacier::Diagnostic::Severity::Warning) {
      ++warnings;
    }
  });

  std::error_code ec;
  const auto path = fs::temp_directory_path(ec) / std::format("ore-fonts-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  CHECK(!ec && fs::create_directory(path, ec));
  Scratch cleanup{path};
  const auto dir = path / "fonts";
  CHECK(fs::create_directory(dir, ec));
  CHECK(fs::copy_file(argv[1], dir / "Project Font.TTF", ec));
  CHECK(fs::copy_file(argv[1], dir / "fallback.ttf", ec));
  CHECK(fs::copy_file(argv[1], path / "outside.ttf", ec));
  std::ofstream(dir / "gamefont.css") << R"(/* src:url(fallback.ttf) */
@font-face {font-family: Test; src:url("Project Font.TTF")}
@font-face {src: url(fallback.ttf) format("truetype");})";
  ProjectFonts project(fonts, diagnostics);
  project.setProject(path, {});
  CHECK(fonts.fallbackFamilies() == original);
  project.setEnabled(true);
  CHECK(warnings == 0 && fonts.defaultFont() == normal && fonts.fallbackFamilies().size() == original.size() + 2);
  auto firstProjectFont = [&]() -> const glacier::FontDescriptor* {
    for (const auto& family : fonts.fallbackFamilies()) {
      if (ProjectFonts::isAlias(family)) {
        return fonts.findFont(family);
      }
    }

    return nullptr;
  };

  CHECK(firstProjectFont() && firstProjectFont()->assetPath.ends_with("Project Font.TTF"));
  project.setEnabled(false);
  CHECK(fonts.fallbackFamilies() == original);
  CHECK(std::ranges::none_of(fonts.registeredFonts(), [](const auto& face) {
    return ProjectFonts::isAlias(face.family);
  }));
  project.setProject(path, {{"advanced", {{"mainFontFilename", "fallback.ttf"}}}});
  project.setEnabled(true);
  CHECK(firstProjectFont() && firstProjectFont()->assetPath.ends_with("fallback.ttf"));
  CHECK(fonts.fallbackFamilies().size() == original.size() + 2);
  CHECK(fs::remove(dir / "gamefont.css", ec));
  project.setProject(path, {{"advanced", {{"mainFontFilename", "../outside.ttf"}}}});
  CHECK(warnings == 1 && fonts.fallbackFamilies() == original);
  project.setEnabled(true);
  CHECK(warnings == 1);
  std::ofstream(dir / "broken.ttf") << "invalid";
  project.setProject(path, {{"advanced", {{"mainFontFilename", "broken.ttf"}}}});
  CHECK(warnings == 2 && fonts.fallbackFamilies() == original);
  project.setProject(path / "absent", {});
  CHECK(warnings == 3 && fonts.fallbackFamilies() == original && !diagnostics.hasErrors());
  project.setEnabled(false);
  project.setProject(path / "absent", {});
  CHECK(warnings == 3);

  if (argc > 2) {
    const fs::path root = argv[2];
    auto items = Json::parse(std::ifstream(root / "data/Items.json"), nullptr, false);
    CHECK(items.is_array());
    const std::string symbol = "\uE036";
    CHECK(std::ranges::any_of(items, [&](const auto& item) {
      return item.is_object() && item.value("name", "").starts_with(symbol);
    }));
    const auto before = fonts.shape(symbol).glyphs;
    project.setProject(root, {});
    project.setEnabled(true);
    CHECK(warnings == 3 && firstProjectFont() && firstProjectFont()->assetPath.ends_with("VHPix2.35.ttf"));
    const auto face = *firstProjectFont();
    auto run = fonts.shape(symbol).glyphs;
    CHECK(run.size() == 1 && run.front().glyphId != 0 && run.front().faceId == fonts.shape("A", face).glyphs.front().faceId);
    const auto bitmap = fonts.rasterize(run.front(), normal);
    CHECK(std::ranges::any_of(bitmap.coverage, [](uint8_t v) {
      return v > 0;
    }));
    std::printf("U+E036 %u -> %u in %s (%ux%u)\n", before.front().glyphId, run.front().glyphId, face.assetPath.c_str(), bitmap.width, bitmap.height);
    CHECK(fonts.defaultFont() == normal);
    project.setEnabled(false);
    CHECK(fonts.shape(symbol).glyphs.front().glyphId == before.front().glyphId && fonts.fallbackFamilies() == original);
  }

  return 0;
}
