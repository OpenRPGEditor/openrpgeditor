#include "Editor/Database/EffectList.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/Globals.hpp"
#include "Database/JsonTransaction.hpp"
#include "glacier/Glacier.hpp"
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <print>
#include <source_location>
#include <string>
#include <string_view>

namespace {
void require(bool ok, const std::source_location where = std::source_location::current()) {
  if (!ok) {
    std::println(stderr, "Effect list failed at line {}", where.line());
    std::exit(EXIT_FAILURE); // NOLINT(concurrency-mt-unsafe) Terminate this test process on failure.
  }
}
} // namespace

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

  require(loads == 1 && other.choices()->names().at("commonEvents").at(1) == "Intro");
  events[1]["name"] = "Ending";
  list.setProject("absent-data-directory", &events);
  require(loads == 2 && other.choices()->names().at("commonEvents").at(1) == "Ending");
  other.setProject({});
  require(loads == 3 && list.choices()->names().empty());

  {
    const std::filesystem::path directory("resident-event-data");
    Database database(directory.string(), "", "", false, Database::Purpose::CommandFormatting);
    database.documents = std::make_shared<rpgm::DatabaseDocuments>(directory);
    const auto file = rpgm::files::dataFile(directory, rpgm::files::COMMON_EVENTS);
    const auto rows = Json::array({nullptr, {{"id", 1}, {"name", "Resident"}}, nullptr});
    database.documents->publish(file, std::make_shared<rpgm::JsonTransaction>(rows, rows.dump()));

    editor::EffectChoices choices;
    choices.setProject(directory);
    const auto& labels = choices.names().at("commonEvents");
    require(labels.size() == 3 && labels.at(1) == "Resident" && labels.at(2).empty());
    choices.setProject(directory, &events);
    require(choices.names().at("commonEvents").at(1) == "Ending");

    choices.setProject("absent-data-directory");
    require(choices.names().at("commonEvents").empty());
  }

  {
    const std::filesystem::path directory("same-folder");
    editor::EffectChoices choices;
    int updates = 0;
    const auto observer = choices.changed.connectScoped([&] {
      ++updates;
    });

    for (const auto* name : {"Poison", "Venom"}) {
      Database database(directory.string(), "", "");
      database.documents = std::make_shared<rpgm::DatabaseDocuments>(directory);
      const auto file = rpgm::files::dataFile(directory, rpgm::files::STATES);
      const auto rows = Json::array({nullptr, {{"id", 1}, {"name", name}}});
      database.documents->publish(file, std::make_shared<rpgm::JsonTransaction>(rows, rows.dump()));
      choices.setProject(directory);
      require(choices.names().at("states").at(1) == name);
      choices.renameRecord("states", "/1", "Unsaved");
      choices.setProject(directory);
      require(choices.names().at("states").at(1) == "Unsaved");
      choices.setDrafts({.states = &rows});
      require(choices.names().at("states").at(1) == name);
    }

    require(updates == 6);
  }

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

  {
    const auto states = Json::array({nullptr, {{"name", "Poison"}}});
    list.choices()->setDrafts({.states = &states});
    list.setEntries(false, Json::array({{{"code", 21}, {"dataId", 1}, {"value1", 0.45}, {"value2", 0}}}));
    paint();
    require(click(48, 46, 2));
    paint();
    require(click(755, 298));
    list.choices()->renameRecord("states", "/1", "Venom");
    require(list.isEditing() && commits == 0);
    const auto removed = Json::array({nullptr});
    list.choices()->setDrafts({.states = &removed});
    require(list.isEditing() && commits == 0);
    list.choices()->setDrafts({.states = &states});
    require(key(KeyEnter));
    require(commits == 1 && entries.at(0).at("dataId") == 1 && entries.at(0).at("value1") == 0.46);
    commits = 0;
    entries.clear();
    list.setEntries(false, entries);
  }

  // Both steppers edit the draft. Escape must leave the original row untouched.
  const Json recovery{{"code", 11}, {"dataId", 0}, {"value1", 0.45}, {"value2", 17}, {"plugin", "keep"}};
  entries = Json::array({recovery});
  list.setEntries(false, entries);
  for (const bool apply : {false, true}) {
    paint();
    require(click(48, 46, 2));
    paint();
    require(click(355, 240) && click(355, 298));
    require(list.isEditing() && commits == 0 && entries.at(0) == recovery);
    require(key(apply ? KeyEnter : KeyEscape) && !list.isEditing());
    if (!apply) {
      require(commits == 0 && entries.at(0) == recovery);
    }
  }

  auto reduced = recovery;
  reduced.at("value1") = 0.44;
  reduced.at("value2") = 16;
  require(commits == 1 && entries == Json::array({reduced}));

  // Visit each category by pointer, including a return to the first tab.
  constexpr std::array tabCenters{170.F, 250.F, 329.F, 404.F, 468.F, 544.F};
  constexpr std::array codes{11, 21, 31, 41, 51, 61};
  constexpr std::array effectDefaults{0, 1, 5, 0};
  constexpr std::array traitDefaults{0, 1, 0, 0, 0, 0};
  for (const bool trait : {false, true}) {
    traits = trait;
    const Json original = trait ? Json{{"code", 11}, {"dataId", 1}, {"value", 0.45}, {"plugin", "keep"}} : recovery;
    const auto count = trait ? traitDefaults.size() : effectDefaults.size();
    for (std::size_t tab = 1; tab <= count; ++tab) {
      entries = Json::array({original});
      list.setEntries(traits, entries);
      commits = 0;
      paint();
      require(click(48, 46, 2));
      paint();
      const auto category = tab % count;
      if (category == 0) {
        require(click(tabCenters.at(1), 180));
        paint();
      }

      require(click(tabCenters.at(category), 180));
      paint();
      require(list.isEditing() && commits == 0);
      require(key(KeyEnter) && !list.isEditing());
      if (category == 0) {
        require(commits == 0 && entries.at(0) == original);
      } else {
        const auto& entry = entries.at(0);
        require(commits == 1 && entry.at("plugin") == "keep");
        require(entry.at("code") == codes.at(category));
        if (trait) {
          require(entry.at("value") == traitDefaults.at(category) && !entry.contains("value1") && !entry.contains("value2"));
        } else {
          require(entry.at("value1") == effectDefaults.at(category) && entry.at("value2") == 0 && !entry.contains("value"));
        }
      }
    }
  }

  // A plugin can supply values outside the authoring range. Only changed
  // fields should be validated or written back.
  for (const bool trait : {false, true}) {
    traits = trait;
    const auto source = trait ? Json{{"code", 11}, {"dataId", 1}, {"value", 15.0}} : Json{{"code", 11}, {"dataId", 0}, {"value1", 1.5}, {"value2", 17}};
    list.setEntries(traits, Json::array({source}));
    paint();
    require(click(48, 46, 2));
    paint();
    require(key(KeyEnter) && !list.isEditing() && commits == 0);
  }

  traits = false;
  const Json imported{{"code", 11}, {"value1", 1.5}, {"value2", 17}, {"extension", "kept"}};
  list.setEntries(false, Json::array({imported}));
  paint();
  require(click(48, 46, 2));
  paint();
  require(click(753, 298));
  require(key(KeyEnter) && !list.isEditing() && commits == 1);
  auto expected = imported;
  expected.at("value2") = 18;
  require(entries == Json::array({expected}));

  const auto replaceText = [&](float top, const char* value) {
    require(click(450, top));
    require(list.handle(renderer, {.type = KeySelectAll, .control = true}, {}));
    require(list.handle(renderer, {.type = TextInput, .text = value}, {}));
  };

  // Tab from the fixed amount through + and OK to Cancel.
  require(click(48, 46, 2));
  paint();
  replaceText(298, "29");
  for (int step = 0; step < 3; ++step) {
    require(key(KeyTab));
  }

  require(key(KeyEnter) && !list.isEditing() && commits == 1);
  require(entries == Json::array({expected}));

  require(click(48, 46, 2));
  paint();
  replaceText(298, "29");
  require(key(KeyTab) && key(KeyEnter) && list.isEditing());
  require(key(KeyTab) && key(KeyEnter) && !list.isEditing());
  expected.at("value2") = 30;
  require(commits == 2 && entries == Json::array({expected}));

  require(click(48, 46, 2));
  paint();
  replaceText(240, "151");
  require(key(KeyEnter) && list.isEditing() && commits == 2);
  replaceText(240, "12.5");
  replaceText(298, "1.5");
  require(key(KeyEnter) && list.isEditing() && commits == 2);
  require(entries == Json::array({expected}));
  replaceText(298, "-9");
  require(key(KeyEnter) && !list.isEditing() && commits == 3);
  expected.at("value1") = 0.125;
  expected.at("value2") = -9;
  require(entries == Json::array({expected}));
  commits = 0;
  entries.clear();
  list.setEntries(false, entries);

  paint();
  require(click(48, 46));
  require(!list.isEditing());
  require(click(48, 46, 2));
  require(list.isEditing());
  paint();
  require(key(KeyEscape));
  require(!list.isEditing() && commits == 0);
  require(click(48, 139));
  require(list.isEditing());
  paint();
  require(key(KeyEnter));
  require(!list.isEditing() && commits == 1);
  require(entries.size() == 1 && entries.at(0).at("code") == 11 && entries.at(0).at("value1") == 0);
  entries[0]["extension"] = "kept";
  list.setEntries(false, entries);
  require(click(45, 46, 2));
  require(list.isEditing());
  paint();
  require(click(155, 261));
  require(key(KeyEnter));
  require(commits == 2 && entries.at(0).at("code") == 12 && entries.at(0).at("extension") == "kept");
  require(click(48, 46));
  require(key(KeyDelete));
  require(commits == 3 && entries.empty());

  // Enter on Add must append, even with an existing row selected.
  entries = Json::array({expected});
  list.setEntries(false, entries);
  paint();
  require(click(48, 46));
  require(!list.handle(renderer, {.type = KeyTab, .shift = true}, {}));
  require(key(KeyTab) && key(KeyEnter) && list.isEditing());
  paint();
  require(key(KeyEnter) && !list.isEditing());
  require(commits == 4 && entries.size() == 2 && entries.at(0) == expected);

  // Edit the appended row, then remove it using the next button.
  require(key(KeyTab) && key(KeyEnter) && list.isEditing());
  paint();
  replaceText(298, "12");
  require(key(KeyEnter) && !list.isEditing());
  require(commits == 5 && entries.at(1).at("value2") == 12);
  require(key(KeyTab) && key(KeyEnter) && !list.isEditing());
  require(commits == 6 && entries == Json::array({expected}));
  require(!key(KeyTab));
  require(key(KeyDelete) && entries.empty());
  require(commits == 7);

  commits = 0;
  traits = true;
  list.setEntries(true, entries);
  require(click(48, 46, 2));
  paint();
  require(key(KeyEnter));
  require(commits == 1 && entries.at(0).at("code") == 11 && entries.at(0).at("value") == 1);
  require(!entries.at(0).contains("value1"));

  {
    editor::EffectList picker;
    picker.setGeometry({.x = 10, .y = 10, .width = 280, .height = 145});
    picker.setFocused(true);
    auto pair = Json::array({entries.at(0), entries.at(0)});
    pair.at(1).at("dataId") = 42;
    Json remaining;
    picker.changed.connect([&](const Json& data) {
      remaining = data;
    });
    picker.setEntries(true, pair);
    require(picker.selectEntry(1) && !picker.selectEntry(2) && !picker.selectEntry(-1));
    require(remaining.is_null());
    require(picker.handle(renderer, {.type = KeyDelete}, {}));
    require(remaining == Json::array({pair.at(0)}));
    picker.setEntries(true, pair);
    require(picker.selectEntry(1));
    picker.setEntries(true, pair);
    require(picker.selectEntry(0) && picker.handle(renderer, {.type = KeyDelete}, {}));
    require(remaining == Json::array({pair.at(1)}));
  }

  const auto dragAmount = [&](const Json& source, float rowY, double expectedValue) {
    commits = 0;
    entries = Json::array({source});
    list.setEntries(traits, entries);
    paint();
    require(click(48, 46, 2));
    paint();
    require(list.handle(renderer, {.type = MouseDown, .x = 610, .y = rowY, .button = 1}, {.x = 610, .y = rowY}));
    list.handle(renderer, {.type = MouseMove, .x = 502, .y = rowY, .button = 1, .leftButtonHeld = true}, {.x = 502, .y = rowY});
    list.handle(renderer, {.type = MouseUp, .x = 502, .y = rowY, .button = 1}, {.x = 502, .y = rowY});
    require(commits == 0 && entries.front() == source);
    require(key(KeyEnter) && !list.isEditing() && commits == 1);
    auto result = source;
    result.at(traits ? "value" : "value1") = expectedValue;
    require(entries.front() == result);
  };

  traits = false;
  for (const auto code : {EffectCode::Recover_HP, EffectCode::Recover_MP, EffectCode::Add_State, EffectCode::Remove_State}) {
    const bool heal = code == EffectCode::Recover_HP || code == EffectCode::Recover_MP;
    auto source = recovery;
    source.at("code") = magic_enum::enum_integer(code);
    source.at("dataId") = heal ? 0 : 1;
    dragAmount(source, heal ? 240.F : 298.F, heal ? -1. : 0.);
  }

  traits = true;
  const auto dragTrait = [&](TraitCode code, bool hasTarget, double minimum) {
    const Json source{{"code", magic_enum::enum_integer(code)}, {"dataId", hasTarget ? 1 : 0}, {"value", 1}, {"plugin", "keep"}};
    dragAmount(source, hasTarget ? 298.F : 240.F, minimum);
  };

  dragTrait(TraitCode::Element_Rate, true, 0.);
  dragTrait(TraitCode::Debuff_Rate, true, 0.);
  dragTrait(TraitCode::State_Rate, true, 0.);
  dragTrait(TraitCode::Parameter, true, 0.);
  dragTrait(TraitCode::Ex_daa_Parameter, true, -10.);
  dragTrait(TraitCode::Sp_daa_Parameter, true, 0.);
  dragTrait(TraitCode::Attack_State, true, 0.);
  dragTrait(TraitCode::Attack_Speed, false, -1000.);
  dragTrait(TraitCode::Attack_Times__plu_, false, -9.);
  dragTrait(TraitCode::Action_Times__plu_, false, 0.);

  const auto objects = Json::array({nullptr, {{"name", "First"}}, nullptr, {{"name", "Third"}}});
  list.choices()->setDrafts({.skills = &objects, .states = &objects, .commonEvents = &objects});
  const auto changeTarget = [&](Json source, std::string_view search, int expectedId) {
    commits = 0;
    entries = Json::array({source});
    list.setEntries(traits, entries, true);
    paint();
    require(click(48, 46, 2));
    paint();
    require(click(540, 240));
    paint();
    require(key(KeyEscape) && list.isEditing() && commits == 0);
    require(click(540, 240));
    paint();
    require(list.handle(renderer, {.type = TextInput, .text = std::string(search)}, {}));
    require(key(KeyEnter) && list.isEditing() && entries.front() == source && commits == 0);
    paint();
    require(click(640, 489) && !list.isEditing() && commits == 1);
    source.at("dataId") = expectedId;
    require(entries.front() == source);
  };

  for (const bool grouped : {false, true}) {
    list.choices()->setGroupedObjects(grouped);
    traits = false;
    for (const auto code : {EffectCode::Add_State, EffectCode::Remove_State, EffectCode::Learn_Skill, EffectCode::Common_Event}) {
      const Json source{{"code", magic_enum::enum_integer(code)}, {"dataId", 1}, {"value1", 0.45}, {"value2", 0}, {"plugin", "keep"}};
      changeTarget(source, "Third", 3);
      if (code == EffectCode::Add_State) {
        changeTarget(source, "Normal Attack", 0);
      }
    }

    traits = true;
    for (const auto code : {TraitCode::State_Rate, TraitCode::State_Resist, TraitCode::Attack_State, TraitCode::Attack_Skill, TraitCode::Add_Skill, TraitCode::Seal_Skill}) {
      const Json source{{"code", magic_enum::enum_integer(code)}, {"dataId", 1}, {"value", 1.0}, {"plugin", "keep"}};
      changeTarget(source, "Third", 3);
    }
  }

  commits = 0;
  for (int i = 1; i < argc; ++i) {
    const std::filesystem::path dir(argv[i]);
    list.setProject(dir);
    for (const auto file : {rpgm::files::ITEMS, rpgm::files::SKILLS, rpgm::files::CLASSES, rpgm::files::WEAPONS, rpgm::files::ARMORS, rpgm::files::ENEMIES, rpgm::files::STATES}) {
      std::ifstream input(dir / file);
      auto records = Json::parse(input, nullptr, false);
      require(records.is_array());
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
        require(click(46, 46, 2));
        require(list.isEditing());
        require(key(KeyEnter));
        require(!list.isEditing() && commits == 0);
        for (std::size_t row = 1; row < source.size(); ++row) {
          require(list.selectEntry(static_cast<int>(row)));
          require(key(KeyEnter) && list.isEditing());
          require(key(KeyEnter) && !list.isEditing() && commits == 0);
        }
      }
    }
  }

  return 0;
}
