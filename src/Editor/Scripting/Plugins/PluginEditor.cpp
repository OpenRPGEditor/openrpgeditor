#include "Editor/Scripting/Plugins/PluginEditor.hpp"
#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Scripting/Plugins/PluginEditor.ui.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace editor {

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
constexpr auto STARTER = R"(// The designer supplies layout.json after buildUi runs.
void buildUi() {
  ui::label("result", "Ready");
  ui::button("run", "Run");
}

void onUiEvent(const string &in id, const string &in action, const string &in value) {
  if (id == "run") {
    ui::setValue("result", "Hello from AngelScript!");
  }
}
)";
constexpr auto INITIAL_LAYOUT = R"([
  { "type": "Label", "id": "result", "text": "Ready" },
  { "type": "PushButton", "id": "run", "text": "Run" }
]
)";

bool readText(const fs::path& file, std::string& text) {
  std::error_code ec;
  if (!fs::is_regular_file(file, ec) || fs::file_size(file, ec) > 16 * 1024 * 1024 || ec) {
    return false;
  }

  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    return false;
  }

  text.assign(std::istreambuf_iterator<char>(stream), {});
  return !stream.bad();
}

struct Change {
  fs::path path;
  std::string_view contents;
  std::optional<std::string_view> original;
};

// Prepare every script and layout before publishing any of them. Each
// replacement leaves the old path readable right up to the rename.
bool writeFiles(const std::vector<Change>& changes) {
  using File = rpgm::AtomicFile;
  std::vector<std::unique_ptr<File>> staged;
  std::error_code ec;
  const auto unchanged = [&](const Change& file) {
    if (!file.original) {
      return fs::symlink_status(file.path, ec).type() == fs::file_type::not_found;
    }

    std::string current;
    return readText(file.path, current) && current == *file.original;
  };

  for (const auto& file : changes) {
    auto output = std::make_unique<File>(file.path);
    if (!unchanged(file) || !output->stage(file.contents) || !unchanged(file)) {
      return false;
    }

    staged.push_back(std::move(output));
  }

  size_t committed = 0;
  for (const auto& file : changes) {
    if (!staged[committed]->commit(file.original ? File::Mode::Replace : File::Mode::Create)) {
      break;
    }

    ++committed;
  }

  if (committed == changes.size()) {
    return true;
  }

  // Roll back completed files only if nobody changed them in the meantime.
  while (committed) {
    const auto& file = changes[--committed];
    std::string current;
    if (!readText(file.path, current) || current != file.contents) {
      continue;
    }

    if (file.original) {
      File restore(file.path);
      if (restore.stage(*file.original) && readText(file.path, current) && current == file.contents) {
        (void)restore.commit();
      }
    } else {
      fs::remove(file.path, ec);
    }
  }

  return false;
}

std::string field(const Json& object, const char* key, std::string fallback = {}) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : fallback;
}
} // namespace

PluginEditor::PluginEditor(ore::script::PluginUi::RegisterBindings bindings)
: m_bindings(std::move(bindings))
, m_ready(loadForm()) {
  if (!m_ready) {
    // Preserve the scripting API if a development layout cannot load.
    // Only the error label is rendered, and the form cannot take input.
    m_form.setVisible(false);
    m_list = m_form.emplaceChild<glacier::TableView>();
    m_messages = m_form.emplaceChild<glacier::TableView>();
    m_script = m_form.emplaceChild<glacier::ScriptEditor>();
    m_status = m_form.emplaceChild<glacier::Label>();
    m_tools = m_form.emplaceChild<glacier::Widget>();
    m_shaderPanel = m_form.emplaceChild<glacier::Widget>();
  }

  // Keep the running module and designer alive across tab switches.
  // Their own forms and input dispatch stay scoped to these panels.
  auto* tools = m_tools->setLayout<glacier::VBoxLayout>();
  tools->setMargins({});
  m_design = m_tools->emplaceChild<glacier::LayoutEditor>();
  m_runtime = m_tools->emplaceChild<ore::script::PluginUi>();
  tools->addWidget(m_design, 1);
  tools->addWidget(m_runtime, 1);
  m_list->setHeaders({glacier::tr("Plugins")});
  m_messages->setHeaders({glacier::tr("Build"), glacier::tr("Diagnostics")});
  m_messages->setFirstColumnWidth(100);
  m_script->setLanguage({
      .name = "AngelScript",
      .lineComment = "//",
      .keywords =
          {
              "bool", "break",     "class",     "const", "continue", "else",   "false",  "float", "for",  "if",   "in",
              "int",  "interface", "namespace", "null",  "out",      "return", "string", "true",  "uint", "void", "while",
          },
  });
  m_script->setTypeResolver(ore::script::PluginUi::typeResolver(m_bindings));
  m_script->setText(STARTER);
  m_savedScript = m_script->text();
  m_design->setSource(INITIAL_LAYOUT);
  m_savedLayout = m_design->source();
  m_design->setDesignMode(true);
  m_dialog.accepted.connect([this] {
    if (m_creating) {
      create(m_dialog.selectedPath());
    } else {
      open(m_dialog.selectedPath());
    }
  });

  select(Mode::Script);
  m_status->setText(m_ready ? glacier::tr("Create a plugin or open a meta.json or AngelScript file.") : glacier::tr("Could not load the plugin editor."));
}

bool PluginEditor::loadForm() {
  FormBindings form(m_form, "PluginEditor");
  if (!form.load<glacier::generated::PLUGIN_EDITOR>()) {
    return false;
  }

  form.bind(m_workspace, "workspace");
  form.bind(m_list, "plugins");
  form.bind(m_title, "title");
  form.bind(m_script, "source");
  form.bind(m_tools, "tools");
  form.bind(m_shaderPanel, "shaderPanel");
  form.bind(m_messages, "diagnostics");
  form.bind(m_status, "status");
  for (const auto* name : {"new", "open", "refresh", "script", "design", "shaders", "preview", "revert", "save"}) {
    form.bind(m_buttons.emplace_back(), name);
  }

  if (!form.valid()) {
    return false;
  }

  for (auto* button : m_buttons) {
    button->clicked.connect([this, button] {
      action(button->objectName());
    });
  }

  return true;
}

bool PluginEditor::describe(const Path& file, Project& project) {
  std::error_code ec;
  auto path = fs::absolute(file, ec).lexically_normal();
  if (ec) {
    return false;
  }

  if (fs::is_directory(path, ec)) {
    path /= "meta.json";
  }

  if (path.extension() == ".as") {
    project.name = path.stem().string();
    project.file = path;
    project.layout = path;
    project.layout.replace_extension(".json");
    return true;
  }

  if (path.filename() != "meta.json") {
    return false;
  }

  std::string text;
  if (!readText(path, text)) {
    return false;
  }

  const auto meta = Json::parse(text, nullptr, false);
  if (!meta.is_object()) {
    return false;
  }

  const auto root = path.parent_path();
  const auto main = field(meta, "main-script", "main");
  if (main.empty() || Path(main).has_parent_path() || main == "." || main == "..") {
    return false;
  }

  project.name = field(meta, "name", root.filename().string());
  project.version = field(meta, "version");
  project.identifier = field(meta, "identifier");
  project.author = field(meta, "author");
  project.file = root / "src" / (main + ".as");
  project.layout = root / "layout.json";
  return !fs::is_symlink(project.file.parent_path(), ec) && !fs::is_symlink(project.file, ec);
}

void PluginEditor::discover(const Path& projectPlugins, const Path& userPlugins) {
  m_projectRoot = projectPlugins;
  m_userRoot = userPlugins;
  refresh();
}

void PluginEditor::refresh() {
  m_projects.clear();
  m_list->clearRows();
  std::set<Path> scanned;
  for (const auto& root : ore::script::PluginPaths::search(m_projectRoot, m_userRoot)) {
    if (root.empty()) {
      continue;
    }

    std::error_code ec;
    for (fs::directory_iterator it(root, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
      if (!it->is_directory(ec) || (it->is_symlink(ec) && !ore::script::PluginPaths::installed(root))) {
        continue;
      }

      std::error_code error;
      const auto folder = fs::canonical(it->path(), error);
      if (error || !scanned.insert(folder).second || fs::is_symlink(folder / "meta.json", error)) {
        continue;
      }

      Project project;
      if (describe(it->path(), project) && std::ranges::none_of(m_projects, [&](const auto& item) {
            return item.file == project.file;
          })) {
        m_projects.push_back(std::move(project));
      }
    }
  }

  if (!m_current.file.empty() && std::ranges::none_of(m_projects, [this](const auto& item) {
        return item.file == m_current.file;
      })) {
    m_projects.push_back(m_current);
  }

  std::ranges::sort(m_projects, {}, &Project::name);
  for (const auto& project : m_projects) {
    m_list->addRow({project.name});
    if (project.file == m_current.file) {
      m_list->setSelectedRow(m_list->rowCount() - 1);
    }
  }

  if (m_projects.empty()) {
    m_list->addRow({glacier::tr("No plugins found")}, false);
  }
}

bool PluginEditor::create(const Path& directory) {
  if (directory.empty()) {
    return false;
  }

  std::error_code ec;
  const auto root = fs::absolute(directory, ec).lexically_normal();
  if (ec || fs::exists(root, ec) || ec) {
    return fail(glacier::tr("Choose a new plugin folder name."));
  }

  const auto name = root.filename().string();
  std::string identifier = "local.";
  for (unsigned char c : name) {
    identifier += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) ? char(c) : '_';
  }

  const auto metadata = Json{{"name", name}, {"identifier", identifier}, {"version", "1.0.0"}, {"main-script", "main"}, {"type", "plugin"}, {"compiled", false}}.dump(2) + "\n";
  if (!fs::create_directories(root / "src", ec) || !writeFiles({
                                                       {.path = root / "meta.json", .contents = metadata, .original = std::nullopt},
                                                       {.path = root / "src" / "main.as", .contents = m_current.file.empty() ? m_script->text() : STARTER, .original = std::nullopt},
                                                       {.path = root / "layout.json", .contents = m_current.file.empty() ? m_design->source() : INITIAL_LAYOUT, .original = std::nullopt},
                                                   })) {
    return fail(glacier::tr("Could not create the plugin files."));
  }

  return read({root / "src" / "main.as", root / "layout.json", name, "1.0.0", identifier, {}});
}

bool PluginEditor::open(const Path& file, const Path& layout) {
  if (pluginModified()) {
    return fail(glacier::tr("Save or revert your changes before switching plugins."));
  }

  Project project;
  if (!describe(file, project)) {
    return fail(glacier::tr("Select a plugin folder, meta.json or AngelScript file."));
  }

  if (!layout.empty()) {
    project.layout = layout;
  }

  return read(std::move(project));
}

bool PluginEditor::read(Project project) {
  std::string source;
  if (!readText(project.file, source)) {
    return fail(glacier::trFormat("Cannot read {}", project.file.string()));
  }

  std::error_code ec;
  std::string layout;
  const bool external = fs::exists(project.layout, ec);
  if (ec || project.layout == project.file || (external && (!readText(project.layout, layout) || fs::equivalent(project.layout, project.file, ec) || ec))) {
    return fail(glacier::trFormat("Cannot read {}", project.layout.string()));
  }

  m_current = std::move(project);
  m_savedScript = std::move(source);
  m_script->setText(m_savedScript);
  m_hasLayout = external;
  m_savedLayout = external ? std::move(layout) : "[]";
  m_design->setSource(m_savedLayout);
  m_savedLayout = m_design->source();
  m_messages->clearRows();
  select(Mode::Script);
  refresh();
  m_status->setText(m_current.file.string());
  return true;
}

bool PluginEditor::modified() const {
  return pluginModified() || (m_shaders != nullptr && m_shaders->modified());
}

ShaderPreview& PluginEditor::showShaderPreview() {
  if (m_shaders == nullptr) {
    auto* panel = m_shaderPanel->setLayout<glacier::VBoxLayout>();
    panel->setMargins({});
    m_shaders = m_shaderPanel->emplaceChild<ShaderPreview>();
    panel->addWidget(m_shaders, 1);
  }

  select(Mode::Shaders);
  return *m_shaders;
}

bool PluginEditor::pluginModified() const {
  return m_script->text() != m_savedScript || m_design->source() != m_savedLayout;
}

bool PluginEditor::fail(std::string message) {
  m_status->setText(std::move(message));
  return false;
}

bool PluginEditor::save() {
  if (m_current.file.empty()) {
    return fail(glacier::tr("Create a project to save this script."));
  }

  std::vector<Change> files;
  if (m_script->text() != m_savedScript) {
    files.push_back({.path = m_current.file, .contents = m_script->text(), .original = m_savedScript});
  }

  if (m_design->source() != m_savedLayout) {
    if (!m_design->isValid()) {
      return fail(std::string(m_design->error()));
    }

    files.push_back({.path = m_current.layout, .contents = m_design->source(), .original = m_hasLayout ? std::optional<std::string_view>(m_savedLayout) : std::nullopt});
  }

  for (const auto& file : files) {
    std::string original;
    if (file.original && (!readText(file.path, original) || original != *file.original)) {
      return fail(glacier::trFormat("{} changed on disk. Reopen before saving.", file.path.string()));
    }
  }

  if (!writeFiles(files)) {
    return fail(glacier::tr("Could not save the plugin."));
  }

  if (m_design->source() != m_savedLayout) {
    m_hasLayout = true;
  }

  m_savedScript = m_script->text();
  m_savedLayout = m_design->source();
  m_status->setText(glacier::trFormat("Saved {}", m_current.name));
  return true;
}

void PluginEditor::showMessages() {
  m_messages->clearRows();
  for (const auto& entry : m_runtime->diagnostics().entries()) {
    using enum glacier::Diagnostic::Severity;
    switch (entry.severity) {
    case Error:
      m_messages->addRow({glacier::tr("Error"), entry.message});
      break;
    case Warning:
      m_messages->addRow({glacier::tr("Warning"), entry.message});
      break;
    case Info:
      m_messages->addRow({glacier::tr("Info"), entry.message});
      break;
    }
  }
}

bool PluginEditor::loadInto(const Path& manifest, ore::script::PluginUi& runtime, glacier::DiagnosticBag& diagnostics, ore::script::PluginUi::ShaderBackend shaders) const {
  Project project;
  std::string script;
  if (!describe(manifest, project) || !readText(project.file, script)) {
    diagnostics.error("{}", glacier::trFormat("Cannot load plugin from {}", manifest.string()));
    return false;
  }

  std::error_code error;
  std::string layout;
  const bool external = fs::exists(project.layout, error);
  if (error || (external && (fs::is_symlink(project.layout, error) || error || !readText(project.layout, layout)))) {
    diagnostics.error("{}", glacier::trFormat("Cannot read {}", project.layout.string()));
    return false;
  }

  const auto source = external ? std::optional<std::string_view>(layout) : std::nullopt;
  const bool loaded = runtime.loadScript(script, m_bindings, ore::script::PluginUi::directoryForScript(project.file), project.file, source, shaders);
  for (const auto& item : runtime.diagnostics().entries()) {
    diagnostics.add(item.severity, item.message);
  }

  return loaded;
}

bool PluginEditor::run(ore::script::PluginUi::ShaderBackend shaders) {
  const auto layout = m_hasLayout || m_design->source() != m_savedLayout ? std::optional<std::string_view>(m_design->source()) : std::nullopt;
  if (!m_runtime->loadScript(m_script->text(), m_bindings, ore::script::PluginUi::directoryForScript(m_current.file), m_current.file, layout, shaders)) {
    showMessages();
    glacier::DiagnosticBag diagnostics;
    glacier::JsonLayout check;
    select(layout && !check.load(*layout, diagnostics) ? Mode::Design : Mode::Script);
    return fail(m_runtime->diagnostics().lastError());
  }

  showMessages();
  select(Mode::Preview);
  m_status->setText(glacier::tr("Preview running. Changes are not saved until you choose Save."));
  return true;
}

void PluginEditor::select(Mode mode) {
  m_mode = mode;
  m_script->hideCompletion();
  m_script->setFocused(mode == Mode::Script);
  if (m_ready) {
    if (auto* button = m_form.widget("shaders")) {
      button->setEnabled(mode != Mode::Shaders);
    }

    if (auto* button = m_form.widget("script")) {
      button->setEnabled(mode != Mode::Script);
    }

    for (const auto* id : {"new", "open", "refresh", "preview"}) {
      if (auto* button = m_form.widget(id)) {
        button->setEnabled(mode != Mode::Shaders);
      }
    }

    if (auto* button = m_form.widget("design")) {
      button->setEnabled(mode != Mode::Design);
    }
  }

  updateSaveActions();
  setGeometry(geometry());
}

void PluginEditor::action(std::string_view id) {
  if (id == "shaders") {
    showShaderPreview();
    return;
  }

  if (id == "preview") {
    run();
    return;
  }

  if (id == "script") {
    select(Mode::Script);
    return;
  }

  if (id == "design") {
    select(Mode::Design);
    return;
  }

  if (id == "refresh") {
    refresh();
    return;
  }

  if (id == "save" && !m_current.file.empty()) {
    save();
    return;
  }

  if (id == "revert") {
    m_script->setText(m_savedScript);
    m_design->setSource(m_savedLayout);
    select(Mode::Script);
    m_status->setText(glacier::tr("Restored the saved version."));
    return;
  }

  if (pluginModified() && id != "save") {
    fail(glacier::tr("Save or revert your changes before switching plugins."));
    return;
  }

  m_creating = id != "open";
  auto directory = m_projectRoot.empty() ? m_userRoot : m_projectRoot;
  if (m_creating) {
    std::error_code ec;
    if (!directory.empty()) {
      fs::create_directories(directory, ec);
    }
  }

  m_dialog.open({.mode = m_creating ? glacier::FileDialog::Mode::SaveFile : glacier::FileDialog::Mode::OpenFile,
                 .title = m_creating ? glacier::tr("Name a new plugin folder") : glacier::tr("Open a plugin manifest or script"),
                 .directory = directory,
                 .fileName = m_creating ? "MyPlugin" : "",
                 .filters = m_creating ? std::vector<glacier::FileDialog::Filter>{} : std::vector<glacier::FileDialog::Filter>{{glacier::tr("Plugin files"), "as;json"}},
                 .useNative = false});
}

void PluginEditor::setGeometry(const glacier::Rect& area) {
  glacier::Widget::setGeometry(area);
  if (!m_ready) {
    m_status->setGeometry(area);
    return;
  }

  const bool shaders = showingShaders();
  const bool design = m_mode == Mode::Design;
  m_workspace->setVisible(!shaders);
  m_status->setVisible(!shaders);
  m_list->setVisible(!shaders && !design && area.width >= 760);
  m_messages->setVisible(!shaders && !design && m_messages->rowCount() > 0);
  m_script->setVisible(m_mode == Mode::Script);
  m_tools->setVisible(design || m_mode == Mode::Preview);
  m_design->setVisible(design);
  m_runtime->setVisible(m_mode == Mode::Preview);
  m_shaderPanel->setVisible(shaders);
  m_form.setGeometry(area);
}

bool PluginEditor::handleEvent(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (m_dialog.isOpen()) {
    m_dialog.handle(event, geometry());
    return true;
  }

  if (!m_ready) {
    return false;
  }

  m_pointer.update(event);
  const auto point = m_pointer.position;

  if (showingShaders() && m_shaders->choosingFile()) {
    return m_shaders->handleEvent(event);
  }

  if (!showingShaders() && handleViewScrollBars(event, {m_list, m_messages})) {
    return true;
  }

  // Nested previews can reuse toolbar IDs. Route only the outer buttons
  // here and let each active panel own its pointer and keyboard events.
  for (auto* button : m_buttons) {
    if (handleButton(*button, event)) {
      return true;
    }
  }

  if (showingShaders()) {
    return m_shaders->handleEvent(event);
  }

  if (event.type == MouseWheel) {
    if (m_list->isVisible() && m_list->geometry().contains(point)) {
      return m_list->handleWheel(event.y, point);
    }

    if (m_messages->isVisible() && m_messages->geometry().contains(point)) {
      return m_messages->handleWheel(event.y, point);
    }
  }

  if (event.type == MouseMove) {
    m_list->handleMouseMove(point);
    m_messages->handleMouseMove(point);
  }

  if (event.type == MouseDown && event.button == 1) {
    const int row = m_list->isVisible() ? m_list->rowAt(point) : -1;
    if (row >= 0 && row < int(m_projects.size())) {
      if (pluginModified()) {
        return fail(glacier::tr("Save or revert your changes before switching plugins."));
      }

      return read(m_projects.at(static_cast<std::size_t>(row)));
    }

    if (m_messages->isVisible() && m_messages->handleClick(point)) {
      m_status->setText(std::string(m_messages->cellText(m_messages->selectedRow(), 1)));
      return true;
    }
  }

  if (m_mode == Mode::Design) {
    return m_design->handleEvent(event);
  }

  if (m_mode == Mode::Preview) {
    const auto before = m_runtime->diagnostics().entries().size();
    const bool handled = m_runtime->handleEvent(event);
    if (before != m_runtime->diagnostics().entries().size()) {
      showMessages();
      setGeometry(geometry());
    }

    return handled;
  }

  return m_script->handleEvent(event);
}

void PluginEditor::updateSaveActions() {
  if (!m_ready) {
    return;
  }

  const bool dirty = !showingShaders() && pluginModified();
  if (auto* revert = m_form.widget("revert")) {
    revert->setEnabled(dirty);
  }

  if (auto* save = m_form.widget("save")) {
    save->setEnabled(dirty || (!showingShaders() && m_current.file.empty()));
  }
}

void PluginEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m_ready) {
    m_status->render(renderer, theme);
    return;
  }

  const auto name = m_current.file.empty() ? glacier::tr("Untitled plugin") : m_current.name;
  std::string title = name + (pluginModified() ? " *" : "");
  for (const auto& part : {m_current.version, m_current.author, m_current.identifier}) {
    if (!part.empty()) {
      title += "    " + part;
    }
  }

  m_title->setText(title);
  updateSaveActions();

  m_form.render(renderer, theme);
  if (m_dialog.isOpen()) {
    m_dialog.render(renderer, theme);
  }
}
} // namespace editor
