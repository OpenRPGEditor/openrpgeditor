#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "Editor/Scripting/Bindings.hpp"

#include "Database/EventCode.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {
struct Host {
  std::string value;

  void record(const std::string& text) {
    value = text;
  }
};

bool click(ore::script::PluginUi& panel, const std::string& id) {
  auto* button = panel.view().widget(id);
  if (!button) {
    return false;
  }

  const auto bounds = button->geometry();
  glacier::render::InputEvent event;
  event.type = glacier::render::InputEventType::MouseDown;
  event.x = bounds.x + bounds.width * .5f;
  event.y = bounds.y + bounds.height * .5f;
  event.button = 1;
  panel.handleEvent(event);
  event.type = glacier::render::InputEventType::MouseUp;
  return panel.handleEvent(event);
}

bool commandLifetime() {
  using ore::script::CommandEditors;
  using ore::script::CommandEngine;
  using ore::script::PluginUi;
  using Json = nlohmann::ordered_json;
  constexpr std::string_view source = R"(
    void buildUi() {
      ui::registerMvCommand("Wind","editorForm","apply");
    }

    void editorForm() {
      ui::button("probe","Active");
    }

    bool apply() {
      return ui::setArgument("","saved");
    }

    void onUiEvent(const string &in id,const string &in action,const string &in value) {
      if (id=="probe") {
        host::record("called");
      }
    }
  )";

  Host host;
  const auto bind = [&host](ore::script::Bindings& api) {
    api.scope("host").method("record", host, &Host::record);
  };
  const Json initial{{"code", magic_enum::enum_integer(EventCode::Plugin_Command_del_MV)}, {"parameters", Json::array({"Wind east"})}};
  auto command = initial;
  PluginUi form;
  form.setGeometry({.width = 400, .height = 300});
  PluginUi primary;
  PluginUi backup;
  const auto editors = CommandEditors::resolve([&] {
    return std::vector<const PluginUi*>{&primary, &backup};
  });

  // A broken builder must not select the hidden duplicate.
  if (!primary.loadScript(R"(
    void buildUi() {
      ui::registerMvCommand("Wind","editorForm","apply");
    }

    void editorForm() {
      ui::load("{");
    }

    bool apply() {
      return true;
    }
  )") ||
      !backup.loadScript(source, bind) || editors.list(CommandEngine::MV).size() != 1 || editors.open(command, form)) {
    return false;
  }

  if (!primary.loadScript(source, bind) || !editors.open(command, form) || !click(form, "probe") || host.value != "called") {
    return false;
  }

  const auto revision = primary.revision();
  if (primary.loadScript("void buildUi() {", bind) || primary.revision() != revision || !form.applyCommandEditor(command) || command.at("parameters").at(0) != "Wind saved") {
    return false;
  }

  command = initial;
  host.value.clear();
  if (!editors.open(command, form) || !primary.loadScript(source, bind)) {
    return false;
  }

  click(form, "probe");
  if (!host.value.empty() || form.applyCommandEditor(command) || !form.diagnostics().hasErrors() || command != initial || !editors.open(command, form)) {
    return false;
  }

  primary.retireCommandEditors();
  if (!primary.commandEditors(CommandEngine::MV).empty() || form.applyCommandEditor(command) || !editors.open(command, form) || !form.applyCommandEditor(command)) {
    return false;
  }

  command = initial;
  {
    PluginUi temporary;
    if (!temporary.loadScript(source, bind) || !temporary.openCommandEditor(command, form)) {
      return false;
    }
  }

  return !form.applyCommandEditor(command) && command == initial;
}

bool registeredCommands() {
  using Json = nlohmann::ordered_json;
  using ore::script::CommandEngine;

  ore::script::PluginUi plugin;
  constexpr std::string_view source = R"(
    void buildUi() {
      ui::registerCommand(ui::CommandEngine::Both, "Weather", "Wind", "Set wind", "buildWind", "saveWind");
      ui::registerCommand(ui::CommandEngine::MV, "", "Season", "Season", "buildWind", "saveWind");
      ui::registerCommand(ui::CommandEngine::MZ, "Weather", "Fog", "Fog", "buildWind", "saveWind");
    }

    void buildWind() {
      const bool mv = ui::commandEngine() == ui::CommandEngine::MV;
      ui::lineEdit("direction", ui::argument(mv ? "" : "direction"));
    }

    bool saveWind() {
      const string direction = ui::value("direction");
      if (direction == "missing") {
        return true;
      }

      if (ui::commandEngine() == ui::CommandEngine::MV) {
        if (direction == "wrong") {
          return ui::finishCommand("Other east");
        }

        return ui::finishCommand("Wind " + direction);
      }

      if (direction == "wrong") {
        return ui::finishCommand("Wind east");
      }

      dictionary values;
      values.set("direction", direction);
      if (direction == "bad type") {
        values.set("strength", 1);
      } else {
        values.set("strength", "3");
      }

      return ui::finishCommand(values) && direction != "cancel";
    }
  )";

  std::string compiled;
  if (!plugin.compileScript(source, "Weather.as", compiled) || compiled.empty() || !plugin.loadScript(source)) {
    return false;
  }

  const auto mv = plugin.commandEditors(CommandEngine::MV);
  const auto mz = plugin.commandEditors(CommandEngine::MZ);
  if (mv.size() != 2 || mz.size() != 2 || mv.front().command != "Season" || mz.front().command != "Fog" || mv.back().name != "Set wind" || mz.back().engines != CommandEngine::Both ||
      mv.front().supports(CommandEngine::MZ)) {
    return false;
  }

  ore::script::PluginUi form;
  const Json start{{"code", 356}, {"indent", 4}, {"parameters", Json::array({"Other 42"})}, {"extra", true}};
  if (!mv.front().draft(start, CommandEngine::MZ).is_null()) {
    return false;
  }

  auto line = mv.back().draft(start, CommandEngine::MV);
  if (!mv.back().matches(line) || line.at("parameters") != Json::array({"Wind"}) || !plugin.openCommandEditor(line, form)) {
    return false;
  }

  const auto initialLine = line;
  for (const auto* value : {"missing", "wrong", "line\nbreak"}) {
    if (!form.view().setValue("direction", value) || form.applyCommandEditor(line) || line != initialLine) {
      return false;
    }
  }

  if (!form.view().setValue("direction", "east  3") || !form.applyCommandEditor(line) || line.at("parameters").at(0) != "Wind east  3" || line.at("extra") != true || line.at("indent") != 4 ||
      !plugin.openCommandEditor(line, form) || form.view().value("direction") != "east  3") {
    return false;
  }

  auto properties = mz.back().draft(line, CommandEngine::MZ);
  if (properties.at("parameters") != Json::array({"Weather", "Wind", "Set wind", Json::object()})) {
    return false;
  }

  properties.at("parameters").at(3) = Json{{"unknown", 7}, {"direction", "north"}};
  const auto initial = properties;
  if (mz.back().draft(properties, CommandEngine::MZ) != initial || !plugin.openCommandEditor(properties, form) || form.view().value("direction") != "north") {
    return false;
  }

  for (const auto* value : {"missing", "wrong", "bad type", "cancel"}) {
    if (!form.view().setValue("direction", value) || form.applyCommandEditor(properties) || properties != initial) {
      return false;
    }
  }

  if (!form.view().setValue("direction", "west") || !form.applyCommandEditor(properties) || properties.at("parameters").at(3) != Json{{"unknown", 7}, {"direction", "west"}, {"strength", "3"}} ||
      !plugin.openCommandEditor(properties, form) || form.view().value("direction") != "west") {
    return false;
  }

  for (const auto* invalid : {"ui::CommandEngine::None", "ui::CommandEngine(9)"}) {
    auto script = std::string(source);
    script.replace(script.find("ui::CommandEngine::Both"), std::string_view("ui::CommandEngine::Both").size(), invalid);
    if (plugin.loadScript(script) || plugin.commandEditors(CommandEngine::MZ).size() != 2) {
      return false;
    }
  }

  if (!plugin.loadScript(R"(
    class Weather : EditorPlugin {
      void onLoad() override {
        ui::registerCommand(ui::CommandEngine::MV, "", "Wind", "Set wind", "form", "save");
      }
    }

    void form() {
      ui::label("caption", "Wind");
    }

    bool save() {
      return ui::finishCommand("Wind NE");
    }
  )") ||
      plugin.commandEditors(CommandEngine::MV).size() != 1 || !plugin.commandEditors(CommandEngine::MZ).empty() || !plugin.openCommandEditor(line, form) || !form.applyCommandEditor(line) ||
      line.at("parameters").at(0) != "Wind NE") {
    return false;
  }

  return plugin.loadScript(R"(void buildUi() { ui::label("status", "Ready"); })") && plugin.commandEditors(CommandEngine::MZ).empty();
}

bool registeredFileExtensions() {
  ore::script::PluginUi plugin;
  const std::vector<std::string> expected{".map2", ".z", ".1234567890123456"};
  if (!plugin.loadScript(R"(
    void buildUi() {
      plugin::registerFileExtension(".MaP2");
      plugin::registerFileExtension(".map2");
      plugin::registerFileExtension(".Z");
      plugin::registerFileExtension(".1234567890123456");
    }
  )") ||
      plugin.fileExtensions() != expected) {
    return false;
  }

  // A failed reload cannot leak partial registrations or retire the working session.
  for (const auto* suffix : {"", ".", "map", "..bad", ".a/b", ".a-b", ".é", ".12345678901234567"}) {
    const auto source = std::string(R"(void buildUi() { plugin::registerFileExtension(".new"); plugin::registerFileExtension(")") + suffix + R"("); })";
    if (plugin.loadScript(source) || plugin.fileExtensions() != expected) {
      return false;
    }
  }

  return plugin.loadScript(R"(void buildUi() { ui::label("state", "Ready"); })") && plugin.fileExtensions().empty();
}

bool registeredDatabaseTabs() {
  ore::script::PluginUi plugin;
  ore::script::PluginUi panel;
  panel.setGeometry({.x = 0, .y = 0, .width = 960, .height = 640});
  constexpr auto source = R"(
    void buildUi() {
      ui::registerDatabaseTab("weather", "Weather", "weather");
      ui::registerDatabaseTab("bad", "Nested", "nested");
    }

    void weather() {
      ui::lineEdit("state", "Clear");
      ui::button("change", "Change");
    }

    void nested() {
      ui::registerDatabaseTab("other", "Other", "weather");
    }

    void onUiEvent(const string &in id, const string &in action, const string &in value) {
      if (id == "change") {
        ui::setValue("state", "Rain");
      }
    }
  )";

  if (!plugin.loadScript(source)) {
    return false;
  }

  const auto tabs = plugin.databaseTabs();
  if (tabs.size() != 2 || tabs.front().id != "weather" || tabs.front().title != "Weather" || tabs.back().id != "bad" || plugin.openDatabaseTab("weather", plugin)) {
    return false;
  }

  for (const auto* invalid : {
           R"(void buildUi() { ui::registerDatabaseTab("", "Weather", "weather"); } void weather() {})",
           R"(void buildUi() { ui::registerDatabaseTab("weather", "Weather", "weather"); } bool weather() { return true; })",
           R"(void buildUi() { ui::registerDatabaseTab("weather", "Weather", "weather"); ui::registerDatabaseTab("weather", "Other", "weather"); } void weather() {})",
       }) {
    if (plugin.loadScript(invalid) || !plugin.diagnostics().hasErrors()) {
      return false;
    }
  }

  if (!plugin.openDatabaseTab("weather", panel) || panel.view().value("state") != "Clear" || !panel.databaseTabs().empty()) {
    return false;
  }

  if (plugin.openDatabaseTab("missing", panel) || plugin.openDatabaseTab("bad", panel) || !panel.diagnostics().hasErrors() || !click(panel, "change") || panel.view().value("state") != "Rain") {
    return false;
  }

  ore::script::PluginUi other;
  return plugin.openDatabaseTab("weather", other) && other.view().value("state") == "Clear" && panel.view().value("state") == "Rain";
}
} // namespace

int main() {
  if (!commandLifetime()) {
    return 91;
  }

  if (!registeredCommands()) {
    return 90;
  }

  if (!registeredFileExtensions()) {
    return 26;
  }

  if (!registeredDatabaseTabs()) {
    return 25;
  }

  Host host;
  ore::script::PluginUi panel;
  panel.setGeometry({0, 0, 960, 640});
  constexpr auto script = R"(
    void buildUi() {
      ui::load("""[{"id":"name","type":"LineEdit","text":"Map"},{"id":"run","type":"PushButton","text":"Apply","action":"save"}]""");
    }
    void onUiEvent(const string &in id, const string &in action, const string &in value) {
      host::record(id + "/" + action + "/" + value + "/" + ui::value("name"));
      ui::setValue("name", "Done");
    }
  )";
  if (!panel.loadScript(script, [&](ore::script::Bindings& api) {
        api.scope("host").method("record", host, &Host::record);
      })) {
    return 1;
  }

  if (!click(panel, "run") || host.value != "run/save/Apply/Map" || panel.view().value("name") != "Done") {
    return 2;
  }

  // Both compilation failures and invalid designs leave the previous panel and handlers in place.
  if (panel.loadScript("void buildUi() {") || !panel.diagnostics().hasErrors() || panel.loadLayout("{bad")) {
    return 3;
  }

  if (!click(panel, "run") || host.value != "run/save/Apply/Done") {
    return 4;
  }

  if (!panel.setEditing(true) || panel.editor().setSource("{bad") || panel.setEditing(false) || !panel.isEditing()) {
    return 5;
  }

  if (!panel.editor().setSource(R"([{"type":"Label","id":"name","text":"Town"},{"type":"PushButton","id":"run","text":"Go"}])") || !panel.setEditing(false)) {
    return 6;
  }

  if (!click(panel, "run") || host.value != "run/clicked/Go/Town") {
    return 7;
  }

  if (!panel.loadScript(R"(
    void buildUi() {
      ui::beginRow();
      ui::checkBox("enabled", "Enabled", true);
      ui::button("run", "Go");
      ui::endRow();
      ui::lineEdit("field", "Text");
      ui::label("result", "");
    }
    void onUiEvent(const string &in id, const string &in action, const string &in value) {
      if (id == "run")
        ui::setValue("result", ui::value("enabled") + "/" + ui::value("field"));
    }
  )")) {
    return 8;
  }

  if (!click(panel, "run") || panel.view().value("result") != "true/Text") {
    return 9;
  }

  if (panel.loadScript("void buildUi() { ui::beginRow(); }") || !panel.diagnostics().hasErrors()) {
    return 10;
  }

  if (panel.loadScript("void buildUi() { while (true) {} }") || !panel.diagnostics().hasErrors()) {
    return 11;
  }

  using Json = nlohmann::ordered_json;
  ore::script::PluginUi form;
  form.setGeometry({0, 0, 400, 300});
  const auto commands = R"(
    string state = "fresh";
    void buildUi(){
      state = "panel";
      ui::registerMvCommand("Move","buildMove","saveMove");
      ui::registerMzCommand("Weather","Move","buildWeather","saveWeather");
      ui::registerMvCommand("Fail","missing","saveMove");
      ui::registerMvCommand("Hang","buildMove","timeout");
      ui::registerMvCommand("Bad","invalid","saveMove");
    }
    void buildMove(){
      ui::lineEdit("tail",ui::argument(""));
      ui::button("run",state);
    }
    void buildWeather(){ ui::lineEdit("speed",ui::argument("speed")); }
    void invalid(){ ui::load("{"); }
    bool timeout(){ui::setArgument("","changed");while(true){}return false;}
    bool saveMove(){
      state="changed";
      return ui::setArgument("",ui::value("tail"));
    }
    bool saveWeather(){
      if(!ui::setArgument("speed",ui::value("speed")))return false;
      return ui::value("speed")!="cancel";
    }
    void onUiEvent(const string &in id,const string &in action,const string &in value){
      if(id=="run")host::record(state);
    }
  )";
  if (!panel.loadScript(commands, [&](ore::script::Bindings& api) {
        api.scope("host").method("record", host, &Host::record);
      })) {
    return 12;
  }

  Json mv{{"code", 356}, {"indent", 2}, {"parameters", Json::array({"Move  out  7", "extra"})}};
  const auto original = mv;
  if (!panel.openCommandEditor(mv, form) || form.view().value("tail") != " out  7" || !click(form, "run") || host.value != "fresh") {
    return 13;
  }

  if (!form.view().setValue("tail", "in 2") || mv != original || !form.applyCommandEditor(mv) || mv["parameters"] != Json::array({"Move in 2", "extra"})) {
    return 14;
  }

  if (!panel.openCommandEditor(mv, form) || form.view().value("run") != "fresh" || form.view().value("tail") != "in 2") {
    return 15;
  }

  ore::script::PluginUi other;
  if (!other.loadScript(script,
                        [&](ore::script::Bindings& api) {
                          api.scope("host").method("record", host, &Host::record);
                        }) ||
      other.openCommandEditor(mv, form) || form.applyCommandEditor(mv)) {
    return 16;
  }

  for (auto name : {"MoveX", "move", "Other Move", "Fail", "Bad"}) {
    mv["parameters"][0] = name;
    if (panel.openCommandEditor(mv, form)) {
      return 17;
    }
  }

  mv["parameters"][0] = "Hang";
  if (!panel.openCommandEditor(mv, form) || form.applyCommandEditor(mv) || mv["parameters"][0] != "Hang" || !form.diagnostics().hasErrors()) {
    return 18;
  }

  Json mz{{"code", 357}, {"parameters", Json::array({"Weather", "Move", "Display", {{"speed", "7"}, {"extra", {{"key", true}}}}})}};
  const auto untouched = mz;
  if (!panel.openCommandEditor(mz, form) || form.view().value("speed") != "7" || !form.view().setValue("speed", "cancel") || form.applyCommandEditor(mz) || mz != untouched) {
    return 19;
  }

  if (!form.view().setValue("speed", "12") || !form.applyCommandEditor(mz) || mz["parameters"][3]["speed"] != "12" || mz["parameters"][3]["extra"] != untouched["parameters"][3]["extra"]) {
    return 20;
  }

  for (int i = 0; i < 2; ++i) {
    auto mismatch = mz;
    mismatch["parameters"][i] = "Other";
    if (form.applyCommandEditor(mismatch) || panel.openCommandEditor(mismatch, form)) {
      return 21;
    }
  }

  mz["parameters"][3] = nullptr;
  if (panel.openCommandEditor(mz, form) || panel.openCommandEditor(original, panel)) {
    return 22;
  }

  if (panel.loadScript(R"(void buildUi(){ui::registerMvCommand("A","f","g");ui::registerMvCommand("A","f","g");})") || !panel.openCommandEditor(original, form)) {
    return 23;
  }

  return 0;
}
