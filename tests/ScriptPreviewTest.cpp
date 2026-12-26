#include "Editor/Scripting/Preview/ScriptPreview.hpp"
#include "Editor/Scripting/Preview/PreviewGameState.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>

namespace {
using Preview = editor::ScriptPreview;
using Kind = Preview::Command::Kind;
using Version = Preview::Version;

void check(bool ok, const std::source_location& line = std::source_location::current()) {
  if (!ok) {
    std::cerr << "Script preview check failed on line " << line.line() << '\n';
    std::exit(EXIT_FAILURE);
  }
}

Preview::Result run(std::string_view source, Version version = Version::MV) {
  return Preview::run(source, version, 816, 624);
}

void graphics() {
  constexpr auto script = R"(
    const g = new PIXI.Graphics();
    if (!(g instanceof PIXI.Graphics) || SceneManager._scene.addChild(g) !== g) throw "invalid surface";
    console.log(Utils.RPGMAKER_NAME, PIXI.VERSION, Graphics.width, Graphics.boxHeight);
    g.clear().lineStyle(3, 0x123456, 0.5).beginFill(0x3388ff, 0.75);
    g.drawRect(-10, 1, 20, 30).drawRoundedRect(2, 3, 40, 50, 6);
    g.drawCircle(Graphics.boxWidth / 2, Graphics.height / 2, 10);
    g.drawEllipse(100, 72, 40, 18).moveTo(45, 20).lineTo(-2, 70).closePath().endFill();
    graphics.drawRoundedRect(1, 2, 3, 4);
  )";
  for (const auto version : {Version::MV, Version::MZ}) {
    const auto result = run(script, version);
    check(result.error.empty() && result.messages.size() == 1);
    check(result.messages.front() == (version == Version::MV ? "MV 4.5.4 816 624" : "MZ 5.3.12 816 624"));
    const auto& commands = result.commands;
    check(commands.size() == 12 && commands.front().kind == Kind::Clear);
    check(commands.at(1).kind == Kind::LineStyle && commands.at(1).width == 3 && commands.at(1).color == 0x123456 && commands.at(1).alpha == 0.5F);
    check(commands.at(2).kind == Kind::BeginFill && commands.at(2).color == 0x3388ff && commands.at(2).alpha == 0.75F);
    check(commands.at(3).kind == Kind::DrawRect && commands.at(3).x == -10 && commands.at(3).height == 30);
    check(commands.at(4).kind == Kind::DrawRoundedRect && commands.at(4).radius == 6);
    check(commands.at(5).kind == Kind::DrawCircle && commands.at(5).x == 408 && commands.at(5).y == 312 && commands.at(5).radius == 10);
    check(commands.at(6).kind == Kind::DrawEllipse && commands.at(6).width == 40 && commands.at(6).height == 18);
    check(commands.at(7).kind == Kind::MoveTo && commands.at(8).kind == Kind::LineTo && commands.at(8).x == -2);
    check(commands.at(9).kind == Kind::ClosePath && commands.at(10).kind == Kind::EndFill && commands.back().radius == 20);
  }
}

void text() {
  constexpr auto script = R"(
    const label = new PIXI.Text("古城", {fill:"#33ccFF"});
    if (!(label instanceof PIXI.Text)) throw "text instance";
    label.position.set(40,50);
    SceneManager._scene.addChild(label);
    label.text = "Tower";
    label.x = -30;
    label.y = 10;
    label.style.fill = 0x112233;
    SceneManager._scene.addChild(label);
    SceneManager._scene.addChild(new PIXI.Text("plain"));
  )";
  const auto result = run(script, Version::MZ);
  check(result.error.empty() && result.commands.size() == 3);
  const auto& first = result.commands.front();
  const auto& second = result.commands.at(1);
  check(first.kind == Kind::Text && first.text == "古城" && first.color == 0x33ccff && first.x == 40 && first.y == 50);
  check(second.kind == Kind::Text && second.text == "Tower" && second.color == 0x112233 && second.x == -30 && second.y == 10);
  check(result.commands.back().text == "plain" && result.commands.back().color == 0);

  for (const auto* expression : {
           "new PIXI.Text(5)",
           "new PIXI.Text('bad',{fill:'#fffZ99'})",
           "new PIXI.Text('bad',{fill:-1})",
           "new PIXI.Text('test'.repeat(1024))",
           "Object.create(PIXI.Text.prototype)",
       }) {
    const auto invalid = run(std::string("graphics.clear(); SceneManager._scene.addChild(") + expression + ")");
    check(!invalid.error.empty() && invalid.commands.empty());
  }

  const auto getter = run("const label = new PIXI.Text('x',{get fill(){console.log(1);return 0}});SceneManager._scene.addChild(label)");
  check(!getter.error.empty() && getter.messages.empty() && getter.commands.empty());
  const auto excess = run("const label = new PIXI.Text('x'.repeat(1024)); for(let i=0; i<65; ++i) SceneManager._scene.addChild(label)");
  check(!excess.error.empty() && excess.commands.empty());
}

void isolation() {
  constexpr auto source = R"(
    const gui = require('nw.gui');
    const win = gui.Window.get();
    if (win !== nw.Window.get()) throw "window mismatch";
    win.on("close", () => { throw "callback ran"; }).hide().show().close();
    console.log(win.width, win.height, typeof process, typeof window, typeof document, typeof $gameMap, typeof setTimeout);
    console.log(typeof globalThis.previous, Math.random());
    globalThis.previous = 4;
    win.width = 1;
  )";
  const auto first = run(source);
  const auto second = run(source);
  check(first.error.empty() && second.error.empty() && first.messages == second.messages);
  check(first.messages.size() == 2 && first.messages.front() == "816 624 undefined undefined undefined undefined undefined");
  check(first.messages.back().starts_with("undefined "));
  for (const auto* rejected : {
           "require('fs')",
           "require('node:child_process')",
           "require('nw.gui',1)",
           "require({toString(){return 'nw.gui'}})",
           "import('os')",
           "Promise.resolve().then(() => graphics.clear())",
           "SceneManager._scene.addChild({})",
           "new Date()",
           "$gameMap.events()",
           "console.log({})",
       }) {
    const auto result = run(rejected);
    check(!result.error.empty() && result.commands.empty());
  }
}

void failures() {
  for (const auto* expression : {
           "drawRect(1,2,3)",
           "drawCircle(0,0,-1)",
           "drawEllipse(1,2,NaN,3)",
           "drawRect(Infinity,0,2,3)",
           "lineTo('3',5)",
           "lineTo({},1)",
           "moveTo(65536,0)",
           "drawRoundedRect(1,2,3,4,-2)",
           "lineStyle(-1)",
           "beginFill(0x1000000)",
           "beginFill(1.5)",
           "beginFill(1,1.01)",
           "endFill(2)",
           "clear.call({})",
       }) {
    const auto result = run(std::string("graphics.clear(); graphics.") + expression);
    check(!result.error.empty() && result.commands.empty());
  }

  check(!run("let x = ").error.empty());
  check(run("throw new Error('bad input')").error == "bad input");
  const auto getter = run("throw Object.defineProperty(new Error(), 'message', {get(){console.log('getter ran')}})");
  check(!getter.error.empty() && getter.messages.empty());
  check(!run(std::string(Preview::MAX_SOURCE_BYTES + 1, ' ')).error.empty());
  check(!run(std::string_view("a\0b", 3)).error.empty());
  check(!Preview::run("", Version::MZ, 0, 10).error.empty());
  check(!Preview::run("", Version::MZ, 1, Preview::MAX_DIMENSION + 1).error.empty());
  check(run(std::string(Preview::MAX_SOURCE_BYTES, ' ')).error.empty());
}

void budgets() {
  const auto count = std::to_string(Preview::MAX_COMMANDS);
  const auto exact = run("for (let i = 0; i < " + count + "; ++i) graphics.clear()");
  check(exact.error.empty() && exact.commands.size() == Preview::MAX_COMMANDS);
  const auto excess = run("try { for (let i = 0; i <= " + count + "; ++i) graphics.clear() } catch (_) {}");
  check(!excess.error.empty() && excess.commands.empty());
  check(!run("for (let i=0;i<1000;++i) console.log(1)").error.empty());
  check(!run("console.log('x'.repeat(2048))").error.empty());
  check(!run("new Array(16).fill(1).map(()=>'x'.repeat(1000000))").error.empty());
  check(!run("(function recurse(){ return 1 + recurse() })()").error.empty());
  const auto loop = run("graphics.clear(); try { while(true){} } catch (_) { graphics.clear() }");
  check(loop.error.contains("execution limit") && loop.commands.empty());
  const auto clean = run("graphics.beginFill().drawRect(0,0,4,5).endFill()");
  check(clean.error.empty() && clean.commands.size() == 3 && clean.commands.front().alpha == 1);
}

void coordinates() {
  using Json = nlohmann::json;
  using State = editor::PreviewGameState;
  auto game = std::make_shared<State>();
  game->summary = {{"mapId", 42}};
  const auto rows = Json::array({
      Json{{"id", 177}, {"x", 3}, {"y", 4}, {"name", "private"}},
      Json{{"id", 265}, {"x", 7.5}, {"y", 11}},
      Json{{"id", 99}, {"x", true}, {"y", 5}},
      Json{{"id", State::MAX_EVENT_ID + 1}, {"x", 1}, {"y", 1}},
  });
  game->captureEvents(Json{{"mapId", 42}, {"events", rows}});
  check(game->events.size() == 2);
  Preview::observe(game);

  constexpr std::string_view script = R"JS(
    $gameMap._events[177]._x = $gameMap._events[265]._x;
    $gameMap.event(177)._y = $gameMap.event(265)._y;
    console.log($gameMap.event(177)._x, $gameMap._events[177]._y, $gameMap.event(177) === $gameMap._events[177]);
    console.log(typeof $gameMap.event(177).name, typeof $gameMap.event(99), typeof $gameMap.event(-1));
    console.log(typeof ArrayBuffer, typeof Uint8Array, typeof process, typeof fetch, typeof Deno);
  )JS";
  for (const auto version : {Version::MV, Version::MZ}) {
    const auto result = Preview::debug(script, version, 816, 624);
    check(result.error.empty() && result.messages.size() == 3);
    check(result.messages.at(0) == "7.5 11 true");
    check(result.messages.at(1) == "undefined undefined undefined");
    check(result.messages.at(2) == "undefined undefined undefined undefined undefined");
    const auto fresh = Preview::debug("console.log($gameMap.event(177)._x, $gameMap.event(177)._y)", version, 816, 624);
    check(fresh.error.empty() && fresh.messages.at(0) == "3 4");
    check(!run(script, version).error.empty());
  }

  game->summary = {{"mapId", 43}};
  check(Preview::debug("console.log(typeof $gameMap.event(177))", Version::MV, 816, 624).messages.at(0) == "undefined");
  game->captureEvents(Json{{"mapId", 43}, {"events", Json(State::MAX_EVENTS + 1, Json::object())}});
  check(game->events.empty());
  game.reset();
  check(Preview::debug("console.log(typeof $gameMap)", Version::MZ, 816, 624).messages.at(0) == "undefined");
}

void debugging() {
  const auto debug = [](std::string_view source) {
    return Preview::debug(source, Version::MZ, 816, 624);
  };

  check(debug("console.log(debug.attached, typeof $gameMap)").messages.at(0) == "false undefined");
  const auto failure = debug("graphics.clear();\nconst a = 2;\nthrow new Error('line three')");
  check(failure.error == "line three" && failure.line == 3 && failure.column > 0 && failure.commands.empty());
  const auto syntax = debug("const a = 1;\nconst b = ;");
  check(!syntax.error.empty() && syntax.line == 2);
  const auto getter = debug("throw Object.defineProperty(new Error('safe'), 'stack', {get(){console.log('ran')}})");
  check(getter.error == "safe" && getter.messages.empty() && getter.line == 1);
  check(!debug("debug.inspect('bad', {toString(){while(true){}}})").error.empty());
  auto game = std::make_shared<editor::PreviewGameState>();
  game->summary = {{"mapId", 42}, {"gold", 180}, {"player", {{"x", 11}, {"y", 6}, {"direction", 2}}}, {"playtime", 17}};
  game->values.at(0) = nlohmann::json::array({nullptr, true, "unusual"});
  game->values.at(1) = nlohmann::json::array({nullptr, 8, {{"hp", 3}}, false});
  Preview::observe(game);
  check(run("console.log(typeof debug, typeof $gameMap)").messages.at(0) == "undefined undefined");
  constexpr std::string_view snippet = R"JS(console.log(debug.attached, $gameMap.mapId(), $gameParty.gold(), $gamePlayer.x, $gamePlayer.y, $gamePlayer.direction(), $gameSystem.playtime());
    console.log($gameSwitches.value(1), $gameSwitches.value(2), $gameVariables.value(3));
    const actor = $gameVariables.value(2);
    actor.hp = 10;
    debug.inspect("HP", actor.hp);
    debug.inspect("HP", $gameVariables.value(2).hp);
    graphics.drawCircle(2,3,4);
    try { debug.breakpoint(); } catch (_) { console.log("caught"); }
    console.log("past the breakpoint");)JS";
  for (const auto version : {Version::MV, Version::MZ}) {
    const auto result = Preview::debug(snippet, version, 816, 624);
    check(result.error.empty() && result.stopped && result.line == 8 && result.commands.size() == 1);
    check(result.messages.size() == 2 && result.messages.at(0) == "true 42 180 11 6 2 17" && result.messages.at(1) == "true unusual false");
    check(std::ranges::count(result.inspections, "HP", &Preview::Inspection::name) == 1);
    check(std::ranges::find(result.inspections, "HP", &Preview::Inspection::name)->value == "3");
    check(game->values.at(1).at(2).at("hp") == 3);
  }

  check(!debug("$gameVariables.value(-1)").error.empty());
  check(!debug("$gameVariables.value({valueOf(){console.log('ran')}})").error.empty());
  check(!debug("for (let i=0;i<200;i++) debug.inspect(String(i),i)").error.empty());
  auto& deep = game->values.at(1).at(2);
  deep = 7;
  for (int depth = 0; depth < 16; ++depth) {
    nlohmann::json parent = nlohmann::json::array();
    parent.push_back(std::move(deep));
    deep = std::move(parent);
  }

  check(debug("$gameVariables.value(2)").error.empty());
  deep = nlohmann::json::array({deep});
  check(!debug("$gameVariables.value(2)").error.empty());

  game->values.at(1).at(2) = std::string(Preview::MAX_TEXT_BYTES + 1, 'x');
  check(!debug("$gameVariables.value(2)").error.empty());
  game.reset();
  check(debug("console.log(debug.attached, typeof $gameVariables)").messages.at(0) == "false undefined");
}
} // namespace

int main() {
  graphics();
  text();
  isolation();
  failures();
  budgets();
  coordinates();
  debugging();
  return 0;
}
