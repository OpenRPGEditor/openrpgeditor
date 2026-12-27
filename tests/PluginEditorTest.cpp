#include "Editor/Scripting/Plugins/PluginEditor.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace render = glacier::render;
using enum render::InputEventType;

bool click(editor::PluginEditor& editor, std::string_view name) {
  const auto* button = editor.form().widget(name);
  if (button == nullptr || !button->isVisible() || !button->isEnabled()) {
    return false;
  }

  const auto point = glacier::util::rectCenter(button->geometry());
  for (const auto type : {MouseDown, MouseUp}) {
    if (!editor.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1})) {
      return false;
    }
  }

  return true;
}

bool checkLayout(editor::PluginEditor& editor) {
  const auto& form = editor.form();
  const auto* toolbar = form.widget("toolbar");
  const auto* list = form.widget("plugins");
  const auto* title = form.widget("title");
  const auto* status = form.widget("status");
  const auto* messages = form.widget("diagnostics");
  const auto* tools = form.widget("tools");
  const auto* shaders = form.widget("shaderPanel");
  if (toolbar == nullptr || list == nullptr || title == nullptr || status == nullptr || messages == nullptr || tools == nullptr || shaders == nullptr || form.widget("source") != &editor.script()) {
    return false;
  }

  constexpr glacier::Rect area{.x = 12, .y = 24, .width = 1180, .height = 740};
  for (const auto direction : {glacier::LayoutDirection::LeftToRight, glacier::LayoutDirection::RightToLeft}) {
    editor.setLayoutDirection(direction);
    editor.setGeometry(area);
    const auto source = editor.script().geometry();
    const auto files = list->geometry();
    const bool rtl = direction == glacier::LayoutDirection::RightToLeft;
    if (!list->isVisible() || tools->isVisible() || messages->isVisible() || shaders->isVisible() || source.width <= 700 || source.height <= 500 || files.width != 230 ||
        toolbar->geometry().bottom() > title->geometry().y || title->geometry().bottom() > source.y || source.bottom() > status->geometry().y ||
        (rtl ? files.x < source.right() : files.right() > source.x)) {
      return false;
    }

    if (!click(editor, "design") || list->isVisible() || !tools->isVisible() || editor.script().isVisible() || editor.designer().geometry().width != area.width) {
      return false;
    }

    if (!click(editor, "script") || !list->isVisible() || tools->isVisible() || !editor.script().isFocused()) {
      return false;
    }

    editor.setGeometry({.x = 12, .y = 24, .width = 740, .height = 520});
    if (list->isVisible() || editor.script().geometry().width != 740) {
      return false;
    }
  }

  editor.setLayoutDirection(glacier::LayoutDirection::Auto);
  return true;
}
} // namespace

int main() {
  namespace fs = std::filesystem;
  namespace util = glacier::util;
  std::error_code ec;
  const auto temp = fs::temp_directory_path(ec) / std::format("ore-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (ec || !fs::create_directory(temp, ec)) {
    return 1;
  }

  const auto project = temp / "plugins" / "MyPlugin";
  const auto folder = temp / "tools";
  render::Renderer renderer({.backend = render::BackendType::Null, .initialWidth = 1180, .initialHeight = 740});
  if (!renderer.isValid()) {
    return 32;
  }

  editor::PluginEditor editor;
  const auto draw = [&] {
    const auto theme = glacier::Theme::glacier();
    renderer.beginFrame(theme);
    editor.render(renderer, theme);
    renderer.endFrame(false);
  };
  if (!checkLayout(editor)) {
    return 24;
  }

  editor.setGeometry({.width = 1180, .height = 740});
  editor.discover(temp / "plugins", folder);
  draw();
  if (!click(editor, "new") || !editor.handleEvent({.type = KeyEscape}) || fs::exists(project, ec) || !click(editor, "new")) {
    return 33;
  }

  draw();
  if (!editor.handleEvent({.type = KeyEnter}) || !fs::is_regular_file(project / "meta.json", ec) || editor.projectCount() != 1 || editor.modified() || !click(editor, "preview")) {
    return 2;
  }

  if (editor.preview().view().widget("run") == nullptr) {
    return 3;
  }

  if (editor.script().isVisible() || !editor.preview().isVisible() || editor.preview().geometry().width < 720) {
    return 25;
  }

  const auto button = util::rectCenter(editor.preview().view().widget("run")->geometry());
  for (const auto type : {MouseDown, MouseUp}) {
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

  const auto* messages = editor.form().widget("diagnostics");
  if (messages == nullptr || !messages->isVisible() || editor.script().geometry().bottom() > messages->geometry().y || !click(editor, "design") || messages->isVisible() || !click(editor, "script") ||
      !messages->isVisible() || editor.script().text() != "void buildUi() {") {
    return 26;
  }

  editor.script().setText(original + "\n// edited\n");
  if (!editor.designer().setSource(R"([{"type":"LineEdit","id":"name","text":"Test"}])")) {
    return 34;
  }

  draw();
  if (!click(editor, "save") || editor.modified()) {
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
  if (!click(editor, "refresh") || editor.projectCount() != 2 || !click(editor, "open")) {
    return 35;
  }

  draw();
  editor.handleEvent({.type = TextInput, .text = (other / "meta.json").generic_string()});
  if (!editor.handleEvent({.type = KeyEnter}) || !click(editor, "preview") || editor.preview().view().value("label") != "Panel") {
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

  if (!click(editor, "shaders") || !editor.showingShaders() || click(editor, "save") || click(editor, "revert")) {
    return 28;
  }

  auto& shaders = editor.showShaderPreview();
  auto* code = dynamic_cast<glacier::ScriptEditor*>(shaders.form().widget("code"));
  if (!shaders.ready() || code == nullptr || !editor.showingShaders() || shaders.geometry().width < 1000 || code->text().empty()) {
    return 22;
  }

  const auto* workspace = editor.form().widget("workspace");
  const auto* shaderPanel = editor.form().widget("shaderPanel");
  if (workspace == nullptr || shaderPanel == nullptr || workspace->isVisible() || !shaderPanel->isVisible() || shaderPanel->geometry().width != shaders.geometry().width) {
    return 27;
  }

  const auto shader = std::string(code->text());
  code->setText(shader + "\n// retained");
  if (!shaders.modified() || !editor.modified() || !editor.run() || editor.showingShaders() || !editor.showShaderPreview().modified()) {
    return 23;
  }

  if (!click(editor, "script") || editor.showingShaders() || editor.script().text() != previous || !click(editor, "shaders") || code->text() != shader + "\n// retained") {
    return 29;
  }

  if (!click(editor, "script") || !click(editor, "revert") || editor.script().text() != original || !editor.modified() || !shaders.modified()) {
    return 30;
  }

  code->setText(shader);
  if (editor.modified()) {
    return 31;
  }

  editor.script().setText("unsaved work");
  const auto another = folder / "another";
  if (editor.create(another) || fs::exists(another, ec) || editor.script().text() != "unsaved work" || !editor.modified()) {
    return 36;
  }

  editor::PluginEditor draft;
  draft.setGeometry(editor.geometry());
  draft.discover(temp / "drafts", {});
  draft.script().setText("// unsaved draft");
  if (!click(draft, "save") || !draft.handleEvent({.type = KeyEnter}) || draft.modified() || contentsOf(temp / "drafts" / "MyPlugin" / "src" / "main.as") != "// unsaved draft") {
    return 37;
  }

  fs::remove_all(temp, ec);
  return ec ? 12 : 0;
}
