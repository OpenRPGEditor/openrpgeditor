#pragma once

#include "Editor/App/Translation.hpp"
#include "Editor/Database/DatabaseCategory.hpp"

#include <string>
#include <vector>

namespace editor {
struct DatabaseSection {
  std::string title;
  std::vector<std::string> keys;
};

// Keep the order of the database tabs. Only the captions are translated.
// MZ projects can also contain imported MV animation records.
inline std::vector<DatabaseSection> databaseSections(int category, bool mz, bool cells) {
  using glacier::tr;
  switch (category) {
  case categoryId(DatabaseCategory::Actor):
    return {{tr("General Settings"), {"name", "nickname", "classId", "initialLevel", "maxLevel", "profile"}},
            {tr("Images"), {"faceName", "faceIndex", "characterName", "characterIndex", "battlerName"}},
            {tr("Initial Equipment"), {"equips"}},
            {tr("Traits"), {"traits"}},
            {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Class):
    return {{tr("General Settings"), {"name", "expParams"}}, {tr("Parameter Curves"), {"params"}}, {tr("Skills to Learn"), {"learnings"}}, {tr("Traits"), {"traits"}}, {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Skill):
    return {{tr("General Settings"), {"name", "iconIndex", "description", "stypeId", "mpCost", "tpCost", "scope", "occasion"}},
            {tr("Invocation"), {"speed", "successRate", "repeats", "tpGain", "hitType", "animationId"}},
            {tr("Message"), {"messageType", "message1", "message2"}},
            {tr("Required Weapon"), {"requiredWtypeId1", "requiredWtypeId2"}},
            {tr("Damage"), {"damage"}},
            {tr("Effects"), {"effects"}},
            {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Item):
    return {{tr("General Settings"), {"name", "iconIndex", "description", "itypeId", "price", "consumable", "scope", "occasion"}},
            {tr("Invocation"), {"speed", "successRate", "repeats", "tpGain", "hitType", "animationId"}},
            {tr("Damage"), {"damage"}},
            {tr("Effects"), {"effects"}},
            {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Weapon):
    return {{tr("General Settings"), {"name", "iconIndex", "description", "wtypeId", "etypeId", "price", "animationId"}},
            {tr("Parameter Changes"), {"params"}},
            {tr("Traits"), {"traits"}},
            {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Armor):
    return {{tr("General Settings"), {"name", "iconIndex", "description", "atypeId", "etypeId", "price"}}, {tr("Parameter Changes"), {"params"}}, {tr("Traits"), {"traits"}}, {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Enemy):
    return {{tr("General Settings"), {"name", "battlerName", "battlerHue", "params"}},
            {tr("Rewards"), {"exp", "gold"}},
            {tr("Drop Items"), {"dropItems"}},
            {tr("Action Patterns"), {"actions"}},
            {tr("Traits"), {"traits"}},
            {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Troop):
    return {{tr("General Settings"), {"name"}}, {tr("Troop Members"), {"members"}}, {tr("Battle Event"), {"pages"}}};
  case categoryId(DatabaseCategory::State):
    return {{tr("General Settings"), {"name", "iconIndex", "restriction", "priority", "motion", "overlay"}},
            {tr("Removal Conditions"),
             {"removeAtBattleEnd", "removeByRestriction", "autoRemovalTiming", "minTurns", "maxTurns", "removeByDamage", "chanceByDamage", "releaseByDamage", "removeByWalking", "stepsToRemove"}},
            {tr("Messages"), {"messageType", "message1", "message2", "message3", "message4"}},
            {tr("Traits"), {"traits"}},
            {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Animation):
    if (!mz || cells) {
      return {{tr("General Settings"), {"name", "animation1Name", "animation1Hue", "animation2Name", "animation2Hue", "position"}},
              {tr("Frames"), {"frames"}},
              {tr("Sound and Flash Timing"), {"timings"}}};
    }

    return {{tr("General Settings"), {"name", "effectName", "displayType", "scale", "speed", "rotation", "offsetX", "offsetY", "offsetZ"}},
            {tr("Sound Timing"), {"soundTimings"}},
            {tr("Flash Timing"), {"flashTimings"}}};
  case categoryId(DatabaseCategory::Tileset):
    return {{tr("General Settings"), {"name", "mode"}}, {tr("Images"), {"tilesetNames"}}, {tr("Tile Settings"), {"flags"}}, {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::CommonEvent):
    return {{tr("General Settings"), {"name", "trigger", "switchId"}}, {tr("Contents"), {"list"}}};
  case categoryId(DatabaseCategory::System):
    return {
        {tr("Starting Party"), {"partyMembers"}},
        {tr("Game Title"), {"gameTitle"}},
        {tr("Currency"), {"currencyUnit"}},
        {tr("Window Color"), {"windowTone"}},
        {tr("Vehicle Images"), {"boat", "ship", "airship"}},
        {tr("Options"),
         {"optTransparent", "optFollowers", "optSlipDeath", "optFloorDeath", "optDisplayTp", "optExtraExp", "optSideView", "optAutosave", "optKeyItemsNumber", "optSplashScreen", "optMessageSkip"}},
        {tr("Battle Screen"), {"battleSystem", "battleback1Name", "battleback2Name", "battlerName", "battlerHue"}},
        {tr("Music"), {"titleBgm", "battleBgm", "victoryMe", "defeatMe", "gameoverMe"}},
        {tr("Sounds"), {"sounds"}},
        {tr("Starting Positions"), {"startMapId", "startX", "startY"}},
        {tr("Title Screen"), {"title1Name", "title2Name", "optDrawTitle", "titleCommandWindow"}},
        {tr("Menu Commands"), {"menuCommands"}},
        {tr("Item Categories"), {"itemCategories"}},
        {tr("[SV] Magic Skills"), {"magicSkills"}},
        {tr("[SV] Attack Motions"), {"attackMotions"}},
        {tr("Advanced"), {"advanced"}},
        {tr("Editor Settings"), {"editor", "locale", "editMapId", "versionId"}},
        {tr("Battle Test"), {"testBattlers", "testTroopId"}}};
  case categoryId(DatabaseCategory::Types):
    return {{tr("Elements"), {"elements"}}, {tr("Skill Types"), {"skillTypes"}}, {tr("Weapon Types"), {"weaponTypes"}}, {tr("Armor Types"), {"armorTypes"}}, {tr("Equipment Types"), {"equipTypes"}}};
  case categoryId(DatabaseCategory::Terms):
    return {{tr("Basic Statuses"), {"basic"}}, {tr("Parameters"), {"params"}}, {tr("Commands"), {"commands"}}, {tr("Messages"), {"messages"}}};
  case categoryId(DatabaseCategory::GameConstants):
    return {{tr("Options"), {"generateJS"}},
            {tr("Database"), {"actors", "classes", "skills", "items", "weapons", "armors", "enemies", "troops", "states", "animations", "tilesets", "commonEvents"}},
            {tr("Game Data"), {"maps", "switches", "variables"}}};
  case categoryId(DatabaseCategory::Templates):
    return {{tr("Templates"), {"templates"}}, {tr("General Settings"), {"name", "type"}}, {tr("Parameters"), {"parameters"}}, {tr("Contents"), {"commands"}}, {tr("Note"), {"note"}}};
  case categoryId(DatabaseCategory::Mappings):
    return {{tr("Variables"), {"variables"}}, {tr("Switches"), {"switches"}}};
  case categoryId(DatabaseCategory::Documentation):
    return {{tr("Documentation"), {"docs"}}, {tr("Names"), {"names"}}, {tr("Text"), {"texts"}}};
  case categoryId(DatabaseCategory::Locales):
    return {{tr("Locale"), {"locale", "language"}}, {tr("Translations"), {"translations", "texts", "messages"}}};
  default:
    return {};
  }
}
} // namespace editor
