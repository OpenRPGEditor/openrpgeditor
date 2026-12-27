#include "Editor/Scripting/GameScriptTypes.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommandDialog.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Map/Commands/MoveRouteDialog.hpp"
#include "Editor/Scripting/Preview/ScriptPreviewDialog.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/views/ListWidget.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>
#include <source_location>
#include <string>
#include <string_view>

namespace {
using Json = nlohmann::ordered_json;
using enum glacier::render::InputEventType;

void check(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::cerr << "Game script check failed on line " << line.line() << '\n';
    std::exit(EXIT_FAILURE);
  }
}

bool offers(const glacier::ScriptResolution& result, std::string_view name, std::string_view type = {}) {
  const auto item = std::ranges::find(result.suggestions, name, &glacier::ScriptCompletion::name);
  return item != result.suggestions.end() && (type.empty() || item->type == type);
}

void gameTypes(bool mz) {
  glacier::ScriptEditor editor;
  const auto resolve = [&](std::string_view text) {
    editor.setText(std::string(text));
    return editor.resolveAt(text.size());
  };

  ore::script::configureGameScript(editor, mz);
  check(offers(resolve("$gameVari"), "$gameVariables", "Game_Variables"));
  check(offers(resolve("$gameSwitches."), "value", "bool"));
  check(offers(resolve("$gameMap.event(1)."), "eventId", "number"));
  check(offers(resolve("$gameMap.event(1)."), "setOpacity", "void"));
  check(offers(resolve("this."), "character", "Game_Character"));
  check(!offers(resolve("this."), "moveStraight"));
  check(offers(resolve("this.character(-1).move"), "moveStraight"));
  check(offers(resolve("$gameParty.leader().na"), "name", "string"));
  check(offers(resolve("$gameParty.members()[0]."), "gainHp"));
  check(offers(resolve("$gameActors.actor(1).skills()[0]."), "description", "string"));
  check(offers(resolve("$gameActors.actor(1).name().to"), "toUpperCase", "string"));
  check(offers(resolve("$dataMap.events[1].pages[0].list[0]."), "code", "number"));
  check(offers(resolve("$dataItems[1]."), "iconIndex", "number"));
  check(offers(resolve("const hero = $gameActors.actor(2); hero."), "actorId"));
  check(offers(resolve("let place = $gameMap.event(2)\nplace."), "eventId"));
  check(offers(resolve("const unit = $gameMap; { const unit = $gamePlayer; unit."), "followers"));
  check(offers(resolve("const unit = $gameMap; { const unit = $gamePlayer; } unit."), "mapId"));
  check(offers(resolve("$gamePlayer."), "requestAnimation") == !mz);
  check(offers(resolve("$gameTemp."), "requestAnimation") == mz);
  check(offers(resolve("$gameMessage."), "setSpeakerName") == mz);
  check(offers(resolve("PluginManager."), "callCommand") == mz);
  check(resolve("/* $gameActors.").suggestions.empty());
  check(resolve("// $gameScreen.").suggestions.empty());
  check(resolve("'$gameActors.").suggestions.empty());
  check(resolve("`$gameActors.").suggestions.empty());
  check(resolve("unknown.").suggestions.empty());
  check(resolve("$gameVariables.value(1).").suggestions.empty());
  ore::script::configureGameScript(editor, mz, ore::script::GameScriptContext::Movement);
  check(offers(resolve("this."), "moveStraight"));
  check(!offers(resolve("this."), "character"));
  check(offers(resolve("this."), "requestBalloon") == !mz);
}

void commandFields(bool mz) {
  constexpr glacier::Rect bounds{.width = 1080, .height = 720};
  editor::EventCommandDialog dialog;
  dialog.setMZ(mz);
  const auto field = [&](std::string_view name) {
    auto* input = dynamic_cast<glacier::ScriptEditor*>(dialog.findChild(name));
    check(input && input->language().name == "JavaScript");
    return input;
  };

  for (const int code : {355, 655}) {
    const Json command{{"code", code}, {"parameters", {"$gameVariables.setV"}}, {"extension", 7}};
    dialog.open(command);
    dialog.layout(bounds);
    auto* body = field("parameters");
    check(body->isFocused());
    dialog.handle({.type = KeyEnd}, bounds);
    dialog.handle({.type = KeySpace, .control = true}, bounds);
    check(body->completionVisible() && offers(body->completion(), "setValue"));
    dialog.handle({.type = KeyEscape}, bounds);
    check(dialog.isOpen() && dialog.command() == command && !body->completionVisible());
    check(body->requestCompletion());
    dialog.handle({.type = KeyTab}, bounds);
    check(dialog.command().at("parameters").at(0) == "$gameVariables.setValue" && dialog.command().at("extension") == 7);
    dialog.reject();
  }

  dialog.open({{"code", 108}, {"parameters", {"$gameVariables."}}});
  auto* comment = dynamic_cast<glacier::ScriptEditor*>(dialog.findChild("parameters"));
  check(comment && comment->resolveAt(comment->text().size()).suggestions.empty());
  dialog.reject();
  dialog.open({{"code", 111}, {"parameters", {12, "$gameMessage."}}});
  auto* condition = field("conditionScript");
  check(offers(condition->resolveAt(condition->text().size()), "setSpeakerName") == mz);
  dialog.reject();
  dialog.open({{"code", 122}, {"parameters", {1, 1, 0, 4, "$gameParty."}}});
  auto* expression = field("expression");
  check(offers(expression->resolveAt(expression->text().size()), "leader"));
  dialog.reject();

  editor::MoveRouteDialog route;
  route.setMZ(mz);
  route.open({{"list", Json::array({{{"code", 45}, {"parameters", {"this.moveS"}}}})}});
  const auto* steps = dynamic_cast<glacier::ListWidget*>(route.findChild("routeSteps"));
  const auto* palette = dynamic_cast<glacier::ListWidget*>(route.findChild("movementCommands"));
  check(steps != nullptr && palette != nullptr);
  const auto original = editor::CommandView::defaultCommandFont();
  const auto paletteHeight = palette->rowHeight();
  const auto selection = steps->currentRow();
  glacier::ListWidget reference;
  auto larger = original;
  larger.pointSize = 24;
  editor::CommandView::setDefaultCommandFont(larger);
  check(reference.setFont(larger) && steps->rowHeight() == reference.rowHeight());
  check(steps->currentRow() == selection && palette->rowHeight() == paletteHeight);
  editor::CommandView::setDefaultCommandFont(original);
  check(reference.setFont(original) && steps->rowHeight() == reference.rowHeight());

  auto* script = dynamic_cast<glacier::ScriptEditor*>(route.findChild("parameters"));
  check(script && offers(script->resolveAt(script->text().size()), "moveStraight"));
  route.reject();
  route.open({{"list", Json::array({{{"code", 41}, {"parameters", {"this.moveS", 0}}}})}});
  check(script->resolveAt(script->text().size()).suggestions.empty());
  route.reject();
}

void scriptPreview(bool mz) {
  constexpr glacier::Rect bounds{.width = 1050, .height = 720};
  const glacier::render::InputEvent run{.type = KeyFunction, .key = glacier::Key::F5};
  editor::EventCommandDialog dialog;
  dialog.setMZ(mz);
  Json rows = Json::array({
      {{"code", 355}, {"indent", 0}, {"parameters", {"const engine = Utils.RPGMAKER_NAME;"}}, {"extra", 7}},
      {{"code", 655}, {"indent", 0}, {"parameters", {"console.log(engine);"}}, {"extra", 8}},
      {{"code", 0}, {"indent", 0}, {"parameters", Json::array()}},
  });

  const auto original = rows;
  const editor::EventCommandEditor commands(rows);
  const auto joined = commands.merged(1);
  dialog.open(joined);
  dialog.layout(bounds);
  auto* body = dynamic_cast<glacier::ScriptEditor*>(dialog.findChild("parameters"));
  check(body != nullptr && body->isFocused() && body->geometry().height >= 90 && dialog.scriptPreview() == nullptr);
  body->setText("const engine = Utils.RPGMAKER_NAME;\nconsole.log('draft', engine);");
  const auto draft = dialog.command();
  check(draft != joined && dialog.scriptPreview() == nullptr && rows == original);
  auto* button = dynamic_cast<glacier::PushButton*>(dialog.findChild("runScript"));
  check(button != nullptr && button->isVisible());

  dialog.handle(run, bounds);
  const auto* preview = dialog.scriptPreview();
  check(preview != nullptr && preview->isOpen() && dialog.isOpen() && dialog.command() == draft && rows == original);
  const auto* console = dynamic_cast<glacier::MultiLineLabel*>(preview->findChild("console"));
  check(console != nullptr && console->text().contains(mz ? "draft MZ" : "draft MV"));
  dialog.handle({.type = TextInput, .text = "unexpected input"}, bounds);
  dialog.handle(run, bounds);
  check(dialog.command() == draft && preview->isOpen());
  dialog.handle({.type = KeyEscape}, bounds);
  check(dialog.isOpen() && !preview->isOpen() && body->isFocused() && rows == original);

  body->setText("const start = 1;\nthrow new Error('draft failed')");
  check(!preview->isOpen());
  const auto area = button->geometry();
  const float centerX = area.x + (area.width * .5F);
  const float centerY = area.y + (area.height * .5F);
  dialog.handle({.type = MouseMove, .x = centerX, .y = centerY}, bounds);
  dialog.handle({.type = MouseDown, .x = centerX, .y = centerY, .button = 1}, bounds);
  dialog.handle({.type = MouseUp, .x = centerX, .y = centerY, .button = 1}, bounds);
  check(preview->isOpen() && console->text().contains("draft failed") && !console->text().contains("draft M"));
  const auto* source = dynamic_cast<glacier::PushButton*>(preview->findChild("sourceLocation"));
  check(source != nullptr && source->isVisible());
  // The headless test has no render pass. Let the preview lay out its new footer before targeting it.
  dialog.handle({.type = MouseMove, .x = centerX, .y = centerY}, bounds);
  const auto jump = source->geometry();
  check(jump.width > 0 && jump.height > 0);
  const float targetX = jump.x + (jump.width * .5F);
  const float targetY = jump.y + (jump.height * .5F);
  dialog.handle({.type = MouseMove, .x = targetX, .y = targetY}, bounds);
  dialog.handle({.type = MouseDown, .x = targetX, .y = targetY, .button = 1}, bounds);
  dialog.handle({.type = MouseUp, .x = targetX, .y = targetY, .button = 1}, bounds);
  check(!preview->isOpen() && body->isFocused() && body->cursorLine() == 1);
  dialog.reject();
  check(rows == original);
  dialog.open({{"code", 108}, {"parameters", {"console.log('comment')"}}});
  dialog.layout(bounds);
  check(!button->isVisible());
  dialog.handle(run, bounds);
  button->click();
  check(!preview->isOpen() && dialog.isOpen());
  dialog.reject();
}
} // namespace

int main() {
  for (const bool mz : {false, true}) {
    gameTypes(mz);
    commandFields(mz);
    scriptPreview(mz);
  }
}
