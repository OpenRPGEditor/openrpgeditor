#include "Editor/Scripting/Bindings.hpp"
#include "Editor/Scripting/Plugins/PluginTypes.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <angelscript.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <string>
#include <string_view>

namespace {
void check(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::cerr << "Type resolution check failed on line " << line.line() << '\n';
    std::exit(EXIT_FAILURE);
  }
}

bool offers(const glacier::ScriptResolution& result, std::string_view name, std::string_view type = {}) {
  const auto item = std::ranges::find(result.suggestions, name, &glacier::ScriptCompletion::name);
  return item != result.suggestions.end() && (type.empty() || item->type == type);
}

class Host {
public:
  std::string activeProject() {
    ++calls;
    return {};
  }

  int calls{};
};

void enumerations() {
  auto* engine = asCreateScriptEngine();
  check(engine != nullptr);
  check(engine->SetDefaultNamespace("ui") >= 0);
  check(engine->RegisterEnum("CommandEngine") >= 0);
  check(engine->RegisterEnumValue("CommandEngine", "MZ", 1) >= 0);
  const auto types = ore::script::pluginTypes(*engine, {});
  engine->ShutDownAndRelease();

  constexpr std::string_view expression = "ui::CommandEngine::M";
  check(offers(types.resolve(expression, expression.size()), "MZ", "ui::CommandEngine"));
}

void inspect() {
  Host host;
  int registrations{};
  auto resolve = ore::script::PluginUi::typeResolver([&](ore::script::Bindings& api) {
    ++registrations;
    api.scope("custom").scope("tools").method("activeProject", host, &Host::activeProject);
  });

  const auto at = [&](std::string_view source) {
    return resolve(source, source.size());
  };

  check(registrations == 0);
  check(offers(at("ui::line"), "lineEdit"));
  check(offers(at("custom::tools::a"), "activeProject", "string"));
  check(offers(at("custom::tools::activeProject().su"), "substr", "string"));
  check(offers(at("core::padId(4).le"), "length", "uint"));
  check(offers(at("void paint(MapStroke@ stroke) { stroke."), "x", "int"));
  check(!offers(at("void paint(MapStroke@ stroke) { stroke."), "get_x"));
  check(at("void paint(MapStroke@ stroke) { stroke.regionMode").type == "bool");
  check(offers(at("void paint(MapStroke@ stroke) { auto cells = stroke.selectionCells(4, 2); cells[0]."), "y", "int"));
  check(offers(at("void paint(MapStroke@ stroke) { stroke.lineCells(1, 2, 3, 4)[2]."), "x", "int"));
  check(offers(at("void paint(const array<MapCell>@ cells) { cells[0]."), "x", "int"));
  check(offers(at("void paint() { MapCell[] cells; cells."), "length", "uint"));
  check(offers(at("void paint() { MapCell cell; { string cell; cell."), "substr"));
  check(!offers(at("void paint() { MapCell cell; { string cell; } cell."), "substr"));
  check(offers(at("void paint() { MapCell cell; { string cell; } cell."), "x"));
  check(at("void paint() { { MapCell cell; } cell.").suggestions.empty());
  check(offers(at("class Tool : MapTool { void hover(MapStroke@ stroke) { this."), "description", "string"));
  check(offers(at("class Widget { MapCell position; } void draw() { Widget w; w.position."), "y", "int"));
  check(offers(at("class Holder { string title; } void show() { auto h = Holder(); h."), "title", "string"));
  check(offers(at("void f() { auto name = custom::tools::activeProject(); name."), "substr"));
  check(offers(at("string name = custom::tools::activeProject(); void buildUi() { name."), "length"));
  check(at("missing::").suggestions.empty());
  check(at("void buildUi() { // ui::").suggestions.empty());
  check(at("/* ui::").suggestions.empty());
  check(at("void f() { string s = \"ui::").suggestions.empty());
  const auto registration = at("/* ui:: */ ui::reg");
  check(offers(registration, "registerMvCommand"));
  check(offers(registration, "registerMzCommand"));
  check(offers(at("class Loop : Loop { int item; void f() { this."), "item", "int"));

  const std::string draft = "void f() { factory().sta } Result factory() { return Result(); } class Result { string state; }";
  const auto cursor = draft.find("sta") + 2;
  const auto forward = resolve(draft, cursor);
  check(forward.begin == cursor - 2 && forward.end == cursor + 1);
  check(offers(forward, "state", "string"));
  check(registrations == 1 && host.calls == 0);

  glacier::ScriptEditor editor;
  editor.setGeometry({0, 0, 580, 256});
  editor.setFocused(true);
  editor.setTypeResolver(std::move(resolve));
  using enum glacier::render::InputEventType;
  check(editor.handleEvent({.type = TextInput, .text = "void buildUi() { ui::lineE"}));
  check(editor.completionVisible() && offers(editor.completion(), "lineEdit"));
  check(editor.handleEvent({.type = KeyTab}));
  check(editor.text() == "void buildUi() { ui::lineEdit");
  check(registrations == 1 && host.calls == 0);
}
} // namespace

int main() {
  enumerations();
  inspect();
}
