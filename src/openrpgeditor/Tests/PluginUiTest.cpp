#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "Editor/Scripting/Bindings.hpp"

#include "glacier/widgets/containers/LayoutEditor.hpp"

namespace {
struct Host {
  std::string value;
  void record(const std::string& text) { value = text; }
};

bool click(ore::script::PluginUi& panel, const std::string& id) {
  auto* button = panel.view().widget(id);
  if (!button)
    return false;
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
} // namespace

int main() {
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
  if (!panel.loadScript(script, [&](ore::script::Bindings& api) { api.scope("host").method("record", host, &Host::record); }))
    return 1;
  if (!click(panel, "run") || host.value != "run/save/Apply/Map" || panel.view().value("name") != "Done")
    return 2;

  // Both compilation failures and invalid designs leave the previous panel and handlers in place.
  if (panel.loadScript("void buildUi() {") || !panel.diagnostics().hasErrors() || panel.loadLayout("{bad"))
    return 3;
  if (!click(panel, "run") || host.value != "run/save/Apply/Done")
    return 4;
  if (!panel.setEditing(true) || panel.editor().setSource("{bad") || panel.setEditing(false) || !panel.isEditing())
    return 5;
  if (!panel.editor().setSource(R"([{"type":"Label","id":"name","text":"Town"},{"type":"PushButton","id":"run","text":"Go"}])") || !panel.setEditing(false))
    return 6;
  if (!click(panel, "run") || host.value != "run/clicked/Go/Town")
    return 7;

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
  )"))
    return 8;
  if (!click(panel, "run") || panel.view().value("result") != "true/Text")
    return 9;
  if (panel.loadScript("void buildUi() { ui::beginRow(); }") || !panel.diagnostics().hasErrors())
    return 10;
  if (panel.loadScript("void buildUi() { while (true) {} }") || !panel.diagnostics().hasErrors())
    return 11;
  return 0;
}
