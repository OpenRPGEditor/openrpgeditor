#include "Editor/Scripting/Plugins/PluginEditor.hpp"
#include <chrono>
#include <fstream>

int main() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec) / std::format("ore-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (ec || !fs::create_directory(temp, ec)) {
    return 1;
  }

  const auto project = temp / "plugins" / "MyPlugin";
  const auto folder = temp / "tools";
  editor::PluginEditor editor;
  editor.setGeometry({0, 0, 1180, 740});
  editor.discover(temp / "plugins", folder);
  if (!editor.create(project) || editor.projectCount() != 1 || editor.modified() || !editor.run()) {
    return 2;
  }

  if (!editor.preview().view().widget("run")) {
    return 3;
  }

  const auto button = glacier::util::rectCenter(editor.preview().view().widget("run")->geometry());
  using enum glacier::render::InputEventType;
  for (auto type : {MouseDown, MouseUp}) {
    editor.handleEvent({.type = type, .x = button.x, .y = button.y, .button = 1});
  }

  if (editor.preview().view().value("result") != "Hello from AngelScript!") {
    return 4;
  }

  const auto original = std::string(editor.script().text());
  editor.script().setText("void buildUi() {");
  if (!editor.modified() || editor.open(project) || editor.run() || !editor.preview().diagnostics().hasErrors()) {
    return 5;
  }

  editor.script().setText(original + "\n// edited\n");
  if (!editor.designer().setSource(R"([{"type":"LineEdit","id":"name","text":"Test"}])") || !editor.save() || editor.modified()) {
    return 6;
  }

  if (!editor.open(project / "meta.json") || !editor.script().text().contains("// edited") || !editor.run() || editor.preview().view().value("name") != "Test") {
    return 7;
  }

  if (editor.create(project)) {
    return 8;
  }

  const auto other = folder / "other";
  fs::create_directories(other / "src", ec);
  std::ofstream(other / "meta.json") << R"({"name":"Other","main-script":"panel","custom":42})";
  std::ofstream(other / "src" / "panel.as") << R"(void buildUi(){ui::label("label","Panel");})";
  editor.discover(temp / "plugins", folder);
  if (editor.projectCount() != 2 || !editor.open(other) || !editor.run() || editor.preview().view().value("label") != "Panel") {
    return 9;
  }

  const auto previousScript = std::string(editor.script().text());
  ore::script::PluginUi managed;
  glacier::DiagnosticBag diagnostics;
  editor.script().setText("unsaved draft");
  if (!editor.loadInto(project / "meta.json", managed, diagnostics) || managed.view().value("name") != "Test") {
    return 17;
  }

  for (int frame = 0; frame < 600; ++frame) {
    managed.drawPlugin();
  }

  if (editor.script().text() != "unsaved draft" || !editor.modified() || editor.preview().view().value("label") != "Panel") {
    return 18;
  }

  editor.script().setText(previousScript);
  const auto script = other / "src" / "panel.as";
  const auto previous = std::string(editor.script().text());
  editor.script().setText(original);
  if (!editor.designer().setSource(R"([{"type":"Label","text":"Draft"}])")) {
    return 13;
  }

  // The optional layout appeared after open. The staged script must not
  // be installed if creating its companion file would overwrite that edit.
  const auto layout = other / "layout.json";
  std::ofstream(layout) << "external";
  if (editor.save() || !editor.modified()) {
    return 14;
  }

  const auto contentsOf = [](const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), {});
  };

  if (contentsOf(script) != previous || contentsOf(layout) != "external") {
    return 15;
  }

  if (!fs::remove(layout, ec) || !editor.save() || editor.modified() || contentsOf(script) != original || contentsOf(layout) != editor.designer().source()) {
    return 16;
  }

  editor.script().setText(previous);
  std::ofstream(other / "src" / "panel.as") << "// external";
  if (editor.save() || !editor.modified()) {
    return 10;
  }

  std::ifstream file(other / "src" / "panel.as");
  std::string contents;
  std::getline(file, contents);
  file.close();
  if (contents != "// external") {
    return 11;
  }

  fs::remove_all(temp, ec);
  return ec ? 12 : 0;
}
