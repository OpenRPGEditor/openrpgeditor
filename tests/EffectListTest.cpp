#include "Editor/Database/EffectList.hpp"
#include "glacier/Glacier.hpp"
#include <cstdio>
#include <fstream>

#define CHECK(expr)                                                                                                                                                                                    \
  do {                                                                                                                                                                                                 \
    if (!(expr)) {                                                                                                                                                                                     \
      std::fprintf(stderr, "Line %d failed %s\n", __LINE__, #expr);                                                                                                                                    \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

int main(int argc, char** argv) {
  using Json = nlohmann::ordered_json;
  using enum glacier::render::InputEventType;
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 900, .initialHeight = 640});
  editor::EffectList list;
  list.setGeometry({10, 10, 280, 145});
  // A tab switch must reuse names supplied by the project loader, even
  // when CommonEvents.json is unavailable. Reloads replace the index.
  editor::EffectList other(list.choices());
  int loads = 0;
  auto connection = list.choices()->changed.connectScoped([&] {
    ++loads;
  });

  Json events = Json::array({nullptr, {{"name", "Intro"}}});
  list.setProject("absent-data-directory", &events);
  for (int i = 0; i < 100; ++i) {
    other.setProject("absent-data-directory");
  }

  CHECK(loads == 1 && other.choices()->names().at("commonEvents")[1] == "Intro");
  events[1]["name"] = "Ending";
  list.setProject("absent-data-directory", &events);
  CHECK(loads == 2 && other.choices()->names().at("commonEvents")[1] == "Ending");
  other.setProject({});
  CHECK(loads == 3 && list.choices()->names().empty());
  Json entries = Json::array();
  int commits = 0;
  bool traits = false;
  list.changed.connect([&](Json data) {
    ++commits;
    entries = std::move(data);
    list.setEntries(traits, entries);
  });

  list.setEntries(traits, entries);
  auto click = [&](float x, float y, int count = 1) {
    const bool used = list.handle(renderer, {.type = MouseDown, .x = x, .y = y, .button = 1, .clicks = count}, {x, y});
    list.handle(renderer, {.type = MouseUp, .x = x, .y = y, .button = 1, .clicks = count}, {x, y});
    return used;
  };

  auto key = [&](glacier::render::InputEventType type) {
    return list.handle(renderer, {.type = type}, {});
  };

  auto paint = [&] {
    const auto theme = glacier::Theme::defaultTheme();
    renderer.beginFrame(theme);
    list.render(renderer, theme);
    list.renderOverlay(renderer, theme);
    renderer.endFrame(false);
  };

  paint();
  CHECK(click(48, 46));
  CHECK(!list.isEditing());
  CHECK(click(48, 46, 2));
  CHECK(list.isEditing());
  paint();
  CHECK(key(KeyEscape));
  CHECK(!list.isEditing() && commits == 0);
  CHECK(click(48, 139));
  CHECK(list.isEditing());
  paint();
  CHECK(key(KeyEnter));
  CHECK(!list.isEditing() && commits == 1);
  CHECK(entries.size() == 1 && entries[0]["code"] == 11 && entries[0]["value1"] == 0);
  entries[0]["extension"] = "kept";
  list.setEntries(false, entries);
  CHECK(click(45, 46, 2));
  CHECK(list.isEditing());
  paint();
  CHECK(click(155, 261));
  CHECK(key(KeyEnter));
  CHECK(commits == 2 && entries[0]["code"] == 12 && entries[0]["extension"] == "kept");
  CHECK(click(48, 46));
  CHECK(key(KeyDelete));
  CHECK(commits == 3 && entries.empty());
  traits = true;
  list.setEntries(true, entries);
  CHECK(click(48, 46, 2));
  paint();
  CHECK(key(KeyEnter));
  CHECK(commits == 4 && entries[0]["code"] == 11 && entries[0]["value"] == 1);
  CHECK(!entries[0].contains("value1"));
  for (int i = 1; i < argc; ++i) {
    const std::filesystem::path dir(argv[i]);
    list.setProject(dir);
    for (const auto* file : {"Items.json", "Skills.json", "Classes.json", "Weapons.json", "Armors.json", "Enemies.json", "States.json"}) {
      std::ifstream input(dir / file);
      auto records = Json::parse(input, nullptr, false);
      CHECK(records.is_array());
      for (auto& record : records) {
        if (!record.is_object()) {
          continue;
        }

        traits = record.contains("traits");
        const auto& source = record[traits ? "traits" : "effects"];
        if (!source.is_array() || source.empty()) {
          continue;
        }

        list.setEntries(traits, source);
        CHECK(click(46, 46, 2));
        CHECK(list.isEditing());
        CHECK(key(KeyEnter));
        CHECK(commits == 4);
      }
    }
  }

  return 0;
}
