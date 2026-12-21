#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Scripting/ScriptTypes.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"

#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>

namespace ore::script {
namespace {
using Names = std::initializer_list<std::string_view>;

// Signatures are editor hints. They deliberately carry no executable bodies.
void members(ScriptTypes& types, std::string_view owner, const std::string& type, Names declarations) {
  for (const auto entry : declarations) {
    const auto name = entry.substr(0, entry.find('('));
    types.add(owner, std::string(name), type, std::string(entry) + " → " + type);
  }
}

void objects(ScriptTypes& types) {
  const auto object = [&](const char* name, const char* type) {
    types.add({}, name, type);
    types.add({}, type, type);
  };

  object("$gameTemp", "Game_Temp");
  object("$gameSystem", "Game_System");
  object("$gameScreen", "Game_Screen");
  object("$gameTimer", "Game_Timer");
  object("$gameMessage", "Game_Message");
  object("$gameSwitches", "Game_Switches");
  object("$gameVariables", "Game_Variables");
  object("$gameSelfSwitches", "Game_SelfSwitches");
  object("$gameActors", "Game_Actors");
  object("$gameParty", "Game_Party");
  object("$gameTroop", "Game_Troop");
  object("$gameMap", "Game_Map");
  object("$gamePlayer", "Game_Player");
  object("$dataMap", "MapData");
  object("$dataSystem", "SystemData");
  for (const auto name : {"Actor", "Skill", "Item", "Weapon", "Armor", "Enemy", "Troop", "State", "Animation", "Tileset", "CommonEvent", "MapInfo"}) {
    const auto item = std::string(name) + "Data";
    types.add({}, "$data" + std::string(name) + "s", "array<" + item + ">");
    members(types, item, "number", {"id"});
    members(types, item, "string", {"name"});
  }

  types.add({}, "$dataClasses", "array<ClassData>");
  members(types, "SystemData", "string", {"gameTitle", "currencyUnit"});
  members(types, "SystemData", "array<string>", {"switches", "variables", "elements"});
  members(types, "MapData", "number", {"width", "height", "tilesetId"});
  members(types, "MapData", "array<EventData>", {"events"});
  members(types, "MapData", "array<number>", {"data"});
  members(types, "MapData", "string", {"displayName", "note"});
  members(types, "EventData", "string", {"name", "note"});
  members(types, "EventData", "number", {"id", "x", "y"});
  members(types, "EventData", "array<EventPage>", {"pages"});
  members(types, "CommonEventData", "array<EventCommand>", {"list"});
  members(types, "EventPage", "array<EventCommand>", {"list"});
  members(types, "EventCommand", "number", {"code", "indent"});
  members(types, "EventCommand", "array<any>", {"parameters"});
  for (const auto type : {"ActorData", "ClassData", "ItemData", "WeaponData", "ArmorData", "EnemyData", "SkillData", "StateData", "TilesetData"}) {
    members(types, type, "string", {"name", "note"});
    members(types, type, "number", {"id"});
    members(types, type, "Object", {"meta"});
  }

  for (const auto type : {"ItemData", "WeaponData", "ArmorData", "SkillData"}) {
    members(types, type, "number", {"iconIndex"});
    members(types, type, "string", {"description"});
  }
}

void characters(ScriptTypes& types, bool mz) {
  types.inherit("Game_Character", "Game_CharacterBase");
  for (const auto child : {"Game_Player", "Game_Event", "Game_Follower", "Game_Vehicle"}) {
    types.inherit(child, "Game_Character");
  }

  constexpr auto base = "Game_CharacterBase";
  members(types, base, "number",
          {"x", "y", "direction()", "pattern()", "opacity()", "moveSpeed()", "moveFrequency()", "screenX()", "screenY()", "screenZ()", "regionId()", "terrainTag()", "tileId()", "characterIndex()"});
  members(types, base, "string", {"characterName()"});
  members(types, base, "bool",
          {"isMoving()", "isJumping()", "isThrough()", "isTransparent()", "isDirectionFixed()", "canPass(x, y, direction)", "pos(x, y)", "isAnimationPlaying()", "isBalloonPlaying()"});
  members(types, base, "void",
          {"setDirection(direction)", "locate(x, y)", "moveStraight(direction)", "moveDiagonally(horizontal, vertical)", "jump(dx, dy)", "setImage(name, index)", "setPattern(pattern)",
           "setMoveSpeed(speed)", "setMoveFrequency(frequency)", "setOpacity(opacity)", "setBlendMode(mode)", "setThrough(enabled)", "setTransparent(enabled)", "setDirectionFix(enabled)",
           "setWalkAnime(enabled)", "setStepAnime(enabled)", "setPosition(x, y)"});
  if (!mz) {
    members(types, base, "void", {"requestAnimation(animationId)", "requestBalloon(balloonId)"});
    members(types, base, "number", {"animationId()", "balloonId()"});
  }

  members(types, "Game_Character", "void",
          {"moveForward()", "moveBackward()", "moveTowardPlayer()", "moveAwayFromPlayer()", "moveRandom()", "turnTowardPlayer()", "turnAwayFromPlayer()", "turnRight90()", "turnLeft90()", "turn180()",
           "turnRandom()", "moveTowardCharacter(character)", "setMoveRoute(route)", "forceMoveRoute(route)"});
  members(types, "Game_Character", "number", {"findDirectionTo(x, y)"});
  members(types, "Game_Character", "bool", {"isMoveRouteForcing()"});
  members(types, "Game_Player", "Game_Followers", {"followers()"});
  members(types, "Game_Player", "Game_Vehicle", {"vehicle()"});
  members(types, "Game_Player", "bool", {"canMove()", "isDashing()", "isInBoat()", "isInShip()", "isInAirship()", "isInVehicle()", "isTransferring()"});
  members(types, "Game_Player", "void", {"refresh()", "reserveTransfer(mapId, x, y, direction, fade)", "performTransfer()", "showFollowers()", "hideFollowers()", "gatherFollowers()"});
  members(types, "Game_Followers", "Game_Follower", {"follower(index)"});
  members(types, "Game_Followers", "array<Game_Follower>", {"visibleFollowers()"});
  members(types, "Game_Follower", "Game_Actor", {"actor()"});
  members(types, "Game_Event", "number", {"eventId()"});
  members(types, "Game_Event", "EventData", {"event()"});
  members(types, "Game_Event", "EventPage", {"page()"});
  members(types, "Game_Event", "array<EventCommand>", {"list()"});
  members(types, "Game_Event", "void", {"start()", "erase()", "refresh()", "lock()", "unlock()"});
  members(types, "Game_Event", "bool", {"isStarting()", "isNearThePlayer()"});
}

void world(ScriptTypes& types, bool mz) {
  constexpr auto map = "Game_Map";
  members(types, map, "Game_Event", {"event(id)"});
  members(types, map, "array<Game_Event>", {"events()", "eventsXy(x, y)", "eventsXyNt(x, y)", "tileEventsXy(x, y)"});
  members(types, map, "Game_Vehicle", {"vehicle(type)", "boat()", "ship()", "airship()"});
  members(types, map, "array<Game_Vehicle>", {"vehicles()"});
  members(types, map, "TilesetData", {"tileset()"});
  members(types, map, "number",
          {"width()", "height()", "mapId()", "tilesetId()", "tileWidth()", "tileHeight()", "displayX()", "displayY()", "distance(x1, y1, x2, y2)", "regionId(x, y)", "terrainTag(x, y)",
           "eventIdXy(x, y)", "tileId(x, y, z)"});
  members(types, map, "string", {"displayName()", "parallaxName()", "battleback1Name()", "battleback2Name()"});
  members(types, map, "array<number>", {"data()", "layeredTiles(x, y)", "allTiles(x, y)", "tilesetFlags()"});
  members(types, map, "bool",
          {"isPassable(x, y, direction)", "isValid(x, y)", "isEventRunning()", "isLoopHorizontal()", "isLoopVertical()", "isDashDisabled()", "isScrolling()", "isBush(x, y)", "isLadder(x, y)",
           "isCounter(x, y)"});
  members(types, map, "void", {"requestRefresh()", "refresh()", "eraseEvent(id)", "changeTileset(id)", "startScroll(direction, distance, speed)", "setDisplayPos(x, y)"});

  constexpr auto interpreter = "Game_Interpreter";
  members(types, interpreter, "number", {"eventId()", "nextEventCode()", "fadeSpeed()", "_eventId", "_mapId", "_index"});
  members(types, interpreter, "Game_Character", {"character(id)"});
  members(types, interpreter, "EventCommand", {"currentCommand()"});
  members(types, interpreter, "array<EventCommand>", {"_list"});
  members(types, interpreter, "bool", {"isRunning()", "isOnCurrentMap()"});
  members(types, interpreter, "void", {"wait(frames)", "setWaitMode(mode)", "pluginCommand(command, args)", "setupChild(list, eventId)", "terminate()"});
  members(types, "Game_Variables", "any", {"value(variableId)"});
  members(types, "Game_Variables", "void", {"setValue(variableId, value)"});
  members(types, "Game_Switches", "bool", {"value(switchId)"});
  members(types, "Game_Switches", "void", {"setValue(switchId, enabled)"});
  members(types, "Game_SelfSwitches", "bool", {"value(key)"});
  members(types, "Game_SelfSwitches", "void", {"setValue(key, enabled)"});
  members(types, "Game_Temp", "void", {"reserveCommonEvent(id)", "setDestination(x, y)", "clearDestination()"});
  members(types, "Game_Temp", "bool", {"isPlaytest()", "isCommonEventReserved()", "isDestinationValid()"});
  members(types, "Game_Temp", "number", {"destinationX()", "destinationY()"});
  members(types, "Game_Timer", "void", {"start(frames)", "stop()"});
  members(types, "Game_Timer", "number", {"seconds()"});
  members(types, "Game_Timer", "bool", {"isWorking()"});
  members(types, "Game_System", "bool", {"isMenuEnabled()", "isSaveEnabled()", "isEncounterEnabled()", "isFormationEnabled()", "isSideView()"});
  members(types, "Game_System", "void",
          {"enableMenu()", "disableMenu()", "enableSave()", "disableSave()", "enableEncounter()", "disableEncounter()", "enableFormation()", "disableFormation()", "setWindowTone(tone)"});
  members(types, "Game_System", "number", {"playtime()", "saveCount()", "battleCount()", "winCount()", "escapeCount()"});
  members(types, "Game_System", "string", {"playtimeText()"});
  members(types, "Game_Message", "void",
          {"add(text)", "clear()", "newPage()", "setChoices(choices, defaultType, cancelType)", "setFaceImage(name, index)", "setBackground(type)", "setPositionType(type)"});
  members(types, "Game_Message", "string", {"allText()", "faceName()"});
  members(types, "Game_Message", "array<string>", {"choices()"});
  members(types, "Game_Message", "bool", {"hasText()", "isBusy()", "isChoice()"});
  if (mz) {
    members(types, "Game_Temp", "void", {"requestAnimation(targets, animationId, mirror)", "requestBalloon(target, balloonId)", "clearCommonEventReservation()", "setLastActionData(type, value)"});
    members(types, "Game_Temp", "CommonEventData", {"retrieveCommonEvent()"});
    members(types, "Game_Temp", "number", {"lastActionData(type)"});
    members(types, "Game_Message", "void", {"setSpeakerName(name)"});
    members(types, "Game_Message", "string", {"speakerName()"});
    members(types, "Game_Message", "bool", {"isRTL()"});
    members(types, "Game_Timer", "number", {"frames()"});
    members(types, "Game_System", "string", {"mainFontFace()", "numberFontFace()"});
    members(types, "Game_System", "number", {"mainFontSize()", "windowPadding()", "windowOpacity()"});
    members(types, "Game_System", "bool", {"isAutosaveEnabled()"});
  } else {
    members(types, "Game_Temp", "void", {"clearCommonEvent()"});
    members(types, "Game_Temp", "CommonEventData", {"reservedCommonEvent()"});
  }
}

void combat(ScriptTypes& types, bool mz) {
  types.inherit("Game_Party", "Game_Unit");
  types.inherit("Game_Troop", "Game_Unit");
  types.inherit("Game_Actor", "Game_Battler");
  types.inherit("Game_Enemy", "Game_Battler");
  types.inherit("Game_Battler", "Game_BattlerBase");
  members(types, "Game_Actors", "Game_Actor", {"actor(actorId)"});
  members(types, "Game_Unit", "bool", {"isAllDead()", "inBattle()"});
  members(types, "Game_Unit", "array<Game_Battler>", {"members()", "aliveMembers()", "deadMembers()", "movableMembers()"});
  members(types, "Game_Party", "array<Game_Actor>", {"members()", "aliveMembers()", "deadMembers()", "battleMembers()", "allMembers()"});
  members(types, "Game_Party", "Game_Actor", {"leader()", "menuActor()", "targetActor()"});
  members(types, "Game_Party", "array<ItemData>", {"items()"});
  members(types, "Game_Party", "array<ArmorData>", {"armors()"});
  members(types, "Game_Party", "array<WeaponData>", {"weapons()"});
  members(types, "Game_Party", "number", {"size()", "gold()", "maxGold()", "steps()", "highestLevel()", "numItems(item)", "maxItems(item)"});
  members(types, "Game_Party", "bool", {"isEmpty()", "hasItem(item, includeEquip)", "canUse(item)", "hasMaxItems(item)"});
  members(types, "Game_Party", "string", {"name()"});
  members(types, "Game_Party", "void",
          {"addActor(id)", "removeActor(id)", "gainGold(amount)", "loseGold(amount)", "gainItem(item, amount, includeEquip)", "loseItem(item, amount, includeEquip)", "consumeItem(item)",
           "swapOrder(first, second)"});
  members(types, "Game_Troop", "array<Game_Enemy>", {"members()", "aliveMembers()", "deadMembers()"});
  members(types, "Game_Troop", "number", {"expTotal()", "goldTotal()", "turnCount()"});
  members(types, "Game_Troop", "TroopData", {"troop()"});
  members(types, "Game_BattlerBase", "number", {"hp",  "mp",  "tp",  "mhp", "mmp",      "atk",      "def",      "mat",     "mdf",       "agi",        "luk",        "hit",
                                                "eva", "cri", "cnt", "trg", "hpRate()", "mpRate()", "tpRate()", "maxTp()", "param(id)", "xparam(id)", "sparam(id)", "elementRate(id)"});
  members(types, "Game_BattlerBase", "bool", {"isDead()", "isAlive()", "isDying()", "isStateAffected(id)", "isActor()", "isEnemy()", "canMove()", "canUse(item)", "canEquip(item)"});
  members(types, "Game_BattlerBase", "void", {"setHp(value)", "setMp(value)", "setTp(value)", "recoverAll()", "refresh()", "die()", "revive()", "hide()", "appear()", "addParam(id, value)"});
  members(types, "Game_BattlerBase", "array<StateData>", {"states()"});
  members(types, "Game_Battler", "void",
          {"gainHp(value)", "gainMp(value)", "gainTp(value)", "addState(id)", "removeState(id)", "addBuff(id, turns)", "addDebuff(id, turns)", "removeBuff(id)", "clearActions()"});
  members(types, "Game_Battler", "Game_ActionResult", {"result()"});
  members(types, "Game_ActionResult", "number", {"hpDamage", "mpDamage", "tpDamage"});
  members(types, "Game_ActionResult", "bool", {"isHit()", "critical", "missed", "evaded"});
  members(types, "Game_Actor", "ActorData", {"actor()"});
  members(types, "Game_Actor", "ClassData", {"currentClass()"});
  members(types, "Game_Actor", "string", {"name()", "nickname()", "profile()", "faceName()", "characterName()", "battlerName()"});
  members(types, "Game_Actor", "number", {"actorId()", "level", "maxLevel()", "currentExp()", "nextRequiredExp()", "index()", "faceIndex()", "characterIndex()"});
  members(types, "Game_Actor", "bool", {"isBattleMember()", "isLearnedSkill(id)", "hasSkill(id)", "isMaxLevel()", "isEquipped(item)"});
  members(types, "Game_Actor", "array<SkillData>", {"skills()", "usableSkills()"});
  members(types, "Game_Actor", "array<WeaponData>", {"weapons()"});
  members(types, "Game_Actor", "array<ArmorData>", {"armors()"});
  members(types, "Game_Actor", "void",
          {"setName(name)", "setNickname(nickname)", "setProfile(profile)", "learnSkill(id)", "forgetSkill(id)", "gainExp(amount)", "changeExp(exp, show)", "levelUp()", "levelDown()",
           "changeLevel(level, show)", "changeClass(id, keepExp)", "changeEquip(slot, item)", "forceChangeEquip(slot, item)", "clearEquipments()", "optimizeEquipments()"});
  members(types, "Game_Enemy", "EnemyData", {"enemy()"});
  members(types, "Game_Enemy", "string", {"name()", "originalName()"});
  members(types, "Game_Enemy", "number", {"enemyId()", "index()", "exp()", "gold()"});
  if (mz) {
    members(types, "Game_Party", "array<Game_Actor>", {"allBattleMembers()", "hiddenBattleMembers()"});
    members(types, "Game_Actor", "array<number>", {"skillTypes()"});
  }
}

void utilities(ScriptTypes& types, bool mz) {
  members(types, "Game_Screen", "Game_Picture", {"picture(id)"});
  members(types, "Game_Screen", "void",
          {"showPicture(id, name, origin, x, y, scaleX, scaleY, opacity, blendMode)", "erasePicture(id)", "rotatePicture(id, speed)", "tintPicture(id, tone, duration)", "startFadeOut(duration)",
           "startFadeIn(duration)", "startTint(tone, duration)", "startFlash(color, duration)", "startShake(power, speed, duration)", "startZoom(x, y, scale, duration)",
           "changeWeather(type, power, duration)"});
  members(types, "Game_Screen", "void",
          {mz ? "movePicture(id, origin, x, y, scaleX, scaleY, opacity, blend, duration, easing)" : "movePicture(id, origin, x, y, scaleX, scaleY, opacity, blend, duration)"});
  members(types, "Game_Screen", "number", {"brightness()", "shake()", "zoomX()", "zoomY()", "zoomScale()", "maxPictures()"});
  members(types, "Game_Picture", "string", {"name()"});
  members(types, "Game_Picture", "number", {"x()", "y()", "origin()", "scaleX()", "scaleY()", "opacity()", "blendMode()", "angle()"});

  for (const auto name : {"Input", "TouchInput", "Graphics", "PluginManager", "DataManager", "SceneManager", "AudioManager", "SoundManager", "Math", "JSON", "console", "Object", "Array"}) {
    types.add({}, name, name, name);
  }

  members(types, "Input", "bool", {"isPressed(key)", "isTriggered(key)", "isRepeated(key)", "isLongPressed(key)"});
  members(types, "Input", "number", {"dir4", "dir8", "date"});
  members(types, "TouchInput", "bool", {"isPressed()", "isTriggered()", "isRepeated()", "isLongPressed()", "isCancelled()", "isMoved()", "isReleased()"});
  members(types, "TouchInput", "number", {"x", "y", "wheelX", "wheelY"});
  members(types, "Graphics", "number", {"width", "height", "boxWidth", "boxHeight", "frameCount"});
  members(types, "PluginManager", "Object", {"parameters(name)"});
  members(types, "SceneManager", "void", {"goto(scene)", "push(scene)", "pop()", "exit()"});
  members(types, "SceneManager", "bool", {"isSceneChanging()", "isNextScene(scene)", "isPreviousScene(scene)"});
  members(types, "DataManager", "bool", {"isItem(item)", "isWeapon(item)", "isArmor(item)", "isSkill(item)", "isDatabaseLoaded()", "isMapLoaded()"});
  members(types, "AudioManager", "void",
          {"playBgm(bgm, position)", "stopBgm()", "fadeOutBgm(duration)", "playBgs(bgs, position)", "stopBgs()", "playMe(me)", "stopMe()", "playSe(se)", "stopSe()", "stopAll()"});
  members(types, "SoundManager", "void", {"playOk()", "playCancel()", "playCursor()", "playBuzzer()", "playSave()", "playLoad()"});
  if (mz) {
    members(types, "PluginManager", "void", {"callCommand(self, plugin, command, args)", "registerCommand(plugin, command, callback)"});
    members(types, "Input", "void", {"virtualClick(key)"});
    members(types, "TouchInput", "bool", {"isClicked()", "isHovered()"});
  }

  members(types, "Math", "number",
          {"PI", "abs(value)", "ceil(value)", "floor(value)", "max(...values)", "min(...values)", "random()", "randomInt(max)", "round(value)", "sqrt(value)", "pow(base, exponent)", "sin(value)",
           "cos(value)"});
  members(types, "JSON", "string", {"stringify(value)"});
  members(types, "JSON", "any", {"parse(text)"});
  members(types, "console", "void", {"log(...values)", "warn(...values)", "error(...values)"});
  members(types, "Object", "array<string>", {"keys(object)"});
  members(types, "Array", "bool", {"isArray(value)"});
  members(types, "array", "number", {"length", "indexOf(value)", "push(value)", "unshift(value)"});
  members(types, "array", "bool", {"includes(value)", "some(predicate)", "every(predicate)"});
  members(types, "array", "array", {"slice(start, end)", "splice(start, count)", "concat(other)", "filter(predicate)", "map(callback)"});
  members(types, "array", "string", {"join(separator)"});
  members(types, "array", "void", {"forEach(callback)"});
  members(types, "string", "string", {"charAt(index)", "substring(start, end)", "slice(start, end)", "replace(search, value)", "toLowerCase()", "toUpperCase()", "trim()"});
  members(types, "string", "number", {"length", "indexOf(value)", "lastIndexOf(value)"});
  members(types, "string", "bool", {"includes(value)", "startsWith(value)", "endsWith(value)"});
  members(types, "string", "array<string>", {"split(separator)"});
  members(types, "number", "string", {"toFixed(digits)", "toString(radix)"});
  members(types, {}, "number", {"parseInt(text, radix)", "parseFloat(text)", "Number(value)"});
  members(types, {}, "string", {"String(value)"});
}

template <bool MZ, GameScriptContext Context>
const ScriptTypes& symbols() {
  static const auto api = [] {
    ScriptTypes types(ScriptTypes::Language::JavaScript);
    objects(types);
    characters(types, MZ);
    world(types, MZ);
    combat(types, MZ);
    utilities(types, MZ);
    types.add({}, "this", Context == GameScriptContext::Movement ? "Game_Character" : "Game_Interpreter");
    return types;
  }();
  return api;
}
} // namespace

void configureGameScript(glacier::ScriptEditor& editor, bool mz, GameScriptContext context) {
  editor.setLanguage(
      {.name = "JavaScript", .lineComment = "//", .quotes = R"("'`)", .keywords = {"async",  "await", "break", "case",     "catch", "class",  "const",     "continue", "default", "delete", "do",
                                                                                   "else",   "false", "for",   "function", "if",    "in",     "let",       "new",      "null",    "of",     "return",
                                                                                   "switch", "this",  "throw", "true",     "try",   "typeof", "undefined", "var",      "while"}});
  editor.setTypeResolver([mz, context](std::string_view source, std::size_t cursor) {
    if (context == GameScriptContext::Movement) {
      const auto& model = mz ? symbols<true, GameScriptContext::Movement>() : symbols<false, GameScriptContext::Movement>();
      return model.resolve(source, cursor);
    }

    const auto& model = mz ? symbols<true, GameScriptContext::Event>() : symbols<false, GameScriptContext::Event>();
    return model.resolve(source, cursor);
  });
}
} // namespace ore::script
