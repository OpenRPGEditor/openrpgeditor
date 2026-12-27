#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "Database/MapData.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <angelscript.h>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Editor/Scripting/Bindings.hpp"
#include "Editor/Scripting/Plugins/PluginFiles.hpp"
#include "Editor/Scripting/Plugins/PluginImages.hpp"
#include "Editor/Scripting/Plugins/PluginTranslations.hpp"
#include "Editor/Scripting/Plugins/PluginTypes.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"

#include "CoreScript.hpp"
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <scriptarray/scriptarray.h>
#include <scriptbuilder/scriptbuilder.h>
#include <scriptdictionary/scriptdictionary.h>
#include <scriptstdstring/scriptstdstring.h>

namespace ore::script {
namespace {
using Json = nlohmann::ordered_json;
using Clock = std::chrono::steady_clock;

// Only freshly compiled bytes are ever passed to the bytecode loader.
class Bytecode final : public asIBinaryStream {
public:
  int Write(const void* data, asUINT count) override {
    if (count) {
      bytes.append(static_cast<const char*>(data), count);
    }

    return 0;
  }

  int Read(void* data, asUINT count) override {
    if (count > bytes.size() - offset) {
      return -1;
    }

    if (count) {
      std::memcpy(data, bytes.data() + offset, count);
    }

    offset += count;
    return 0;
  }

  std::string bytes;
  size_t offset{};
};

using Command = std::pair<std::string, std::string>;

struct Callbacks {
  std::string build;
  std::string apply;
};

constexpr std::string_view WHITESPACE = " \t\r\n\v\f";

Command commandKey(const Json& command) {
  if (!command.contains("code") || !command.contains("parameters")) {
    return {};
  }

  const auto& args = command["parameters"];
  if (!args.is_array() || args.empty() || !args[0].is_string()) {
    return {};
  }

  const auto& name = args[0].get_ref<const std::string&>();
  if (command["code"] == 356) {
    return {"", name.substr(0, name.find_first_of(WHITESPACE))};
  }

  if (command["code"] == 357 && !name.empty() && args.size() >= 4 && args[1].is_string() && args[3].is_object()) {
    return {name, args[1].get<std::string>()};
  }

  return {};
}

void compilerMessage(const asSMessageInfo* message, void* param) {
  auto& bag = *static_cast<glacier::DiagnosticBag*>(param);
  using enum glacier::Diagnostic::Severity;
  const auto level = message->type == asMSGTYPE_ERROR ? Error : message->type == asMSGTYPE_WARNING ? Warning : Info;
  bag.add(level, std::format("{} ({}, {}) {}", message->section ? message->section : "", message->row, message->col, message->message));
}

void checkDeadline(asIScriptContext* context, void* param) {
  if (Clock::now() >= *static_cast<const Clock::time_point*>(param)) {
    context->Abort();
  }
}
} // namespace

class PluginUi::Session {
public:
  Session(PluginUi& panel, const std::filesystem::path& directory, ProjectRoot project)
  : m_panel(panel)
  , m_diagnostics(panel.diagnostics())
  , m_directory(directory)
  , m_project(std::move(project)) {}

  void setSection(std::string section) {
    m_section = std::move(section);
  }

  ~Session() {
    if (m_loaded) {
      project(false);
      lifecycle("void onUnload()");
    }

    m_tools.clear();
    for (auto& action : m_actions) {
      action.callback->Release();
      if (action.condition) {
        action.condition->Release();
      }
    }

    if (m_instance) {
      m_instance->Release();
    }

    if (m_context) {
      m_context->Release();
    }

    if (m_engine) {
      m_engine->ShutDownAndRelease();
    }
  }

  bool initialize(const RegisterBindings& registerBindings) {
    m_engine = asCreateScriptEngine();
    if (!m_engine || m_engine->SetMessageCallback(asFUNCTION(compilerMessage), &m_diagnostics, asCALL_CDECL) < 0 || m_engine->SetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false) < 0) {
      return fail(glacier::tr("Could not initialize the plugin script engine"));
    }

    RegisterScriptArray(m_engine, true);
    RegisterStdString(m_engine);
    RegisterStdStringUtils(m_engine);
    RegisterScriptDictionary(m_engine);
    if (!m_tools.bind(m_engine) || m_engine->RegisterFuncdef("void ToolbarCallback()") < 0 || m_engine->RegisterFuncdef("bool ToolbarCondition()") < 0 || m_engine->SetDefaultNamespace("editor") < 0 ||
        m_engine->RegisterGlobalFunction("void addToolbarAction(const string &in, const string &in, const string &in, const string &in, ToolbarCallback@+, ToolbarCondition@+)",
                                         asMETHOD(Session, addToolbarAction), asCALL_THISCALL_ASGLOBAL, this) < 0 ||
        m_engine->SetDefaultNamespace("") < 0) {
      return fail(glacier::tr("Could not register plugin tools"));
    }

    Bindings api(*m_engine);
    api.scope("log").method("info", *this, &Session::info);
    m_translations.bind(api);
    api.scope("plugin")
        .method("registerFileExtension", *this, &Session::registerFileExtension)
        .method("readFile", *this, &Session::readPlugin)
        .method("lastReadSucceeded", *this, &Session::pluginReadSucceeded);
    api.scope("project").method("readFile", *this, &Session::readProject).method("lastReadSucceeded", *this, &Session::projectReadSucceeded);
    api.scope("ui")
        .method("loadTranslations", *this, &Session::loadTranslations)
        .method("imageButton", *this, &Session::imageButton)
        .method("setImage", *this, &Session::setImage)
        .method("registerDatabaseTab", *this, &Session::registerDatabaseTab)
        .method("registerMvCommand", *this, &Session::registerMvCommand)
        .method("registerMzCommand", *this, &Session::registerMzCommand)
        .method("argument", *this, &Session::argument)
        .method("setArgument", *this, &Session::setArgument)
        .method("load", *this, &Session::load)
        .method("beginRow", *this, &Session::beginRow)
        .method("endRow", *this, &Session::endRow)
        .method("label", *this, &Session::label)
        .method("button", *this, &Session::button)
        .method("checkBox", *this, &Session::checkBox)
        .method("lineEdit", *this, &Session::lineEdit)
        .method("value", *this, &Session::value)
        .method("setValue", *this, &Session::setValue);
    if (registerBindings) {
      registerBindings(api);
    }

    if (!api.valid()) {
      return fail(api.error());
    }

    return true;
  }

  [[nodiscard]] ScriptTypes types() const {
    return pluginTypes(*m_engine, CORE_SCRIPT);
  }

  bool validate(asIScriptModule* module, const Callbacks* callbacks) {
    const auto entry = callbacks ? std::format("void {}()", callbacks->build) : "void buildUi()";
    m_entry = module->GetFunctionByDecl(entry.c_str());
    if (!m_entry && !callbacks) {
      const auto* base = module->GetTypeInfoByName("EditorPlugin");
      for (asUINT i = 0; base && i < module->GetObjectTypeCount(); ++i) {
        auto* type = module->GetObjectTypeByIndex(i);
        if (type == base || !type->DerivesFrom(base) || (type->GetFlags() & asOBJ_ABSTRACT)) {
          continue;
        }

        if (m_pluginType) {
          return fail(glacier::tr("Expected one EditorPlugin subclass"));
        }

        m_pluginType = type;
        m_entry = type->GetFactoryByDecl(std::format("{}@ {}()", type->GetName(), type->GetName()).c_str());
      }
    }

    if (!m_entry) {
      return fail(glacier::trFormat("The plugin must define {}", entry));
    }

    if (callbacks != nullptr && !callbacks->apply.empty()) {
      m_apply = module->GetFunctionByDecl(std::format("bool {}()", callbacks->apply).c_str());
      if (!m_apply) {
        return fail(glacier::tr("Expected a bool command apply callback without parameters"));
      }
    }

    m_translate = module->GetFunctionByDecl("void onLanguageChanged()");
    if (!m_translate && module->GetFunctionByName("onLanguageChanged")) {
      return fail(glacier::tr("Expected void onLanguageChanged()"));
    }

    m_handler = module->GetFunctionByDecl("void onUiEvent(const string &in, const string &in, const string &in)");
    if (!m_handler && module->GetFunctionByName("onUiEvent")) {
      return fail(glacier::tr("Expected void onUiEvent(const string &in id, const string &in action, const string &in value)"));
    }

    return true;
  }

  static int includeScript(const char* name, const char* from, CScriptBuilder* builder, void* context) {
    auto& session = *static_cast<Session*>(context);
    const std::filesystem::path requested(name);
    if (session.m_directory.empty() || requested.has_root_path() || session.m_includeDepth >= 64) {
      session.fail(glacier::trFormat("Cannot include {} from this plugin", name));
      return -1;
    }

    const auto path = (std::filesystem::path(from).parent_path() / requested).lexically_normal().generic_string();
    std::string bytes;
    const bool read =
        session.m_offline ? PluginFiles::readProject(session.m_directory, path, bytes, session.m_diagnostics) : PluginFiles::read(session.m_directory, path, bytes, session.m_diagnostics);
    if (!read) {
      return -1;
    }

    ++session.m_includeDepth;
    const int result = builder->AddSectionFromMemory(path.c_str(), bytes.c_str(), static_cast<unsigned>(bytes.size()));
    --session.m_includeDepth;
    return result;
  }

  bool compile(std::string_view source, const std::string& section, const RegisterBindings& registerBindings, const Callbacks* callbacks, Bytecode* output = nullptr) {
    if (!initialize(registerBindings)) {
      return false;
    }

    m_offline = output != nullptr && !PluginPaths::installed(m_directory.parent_path());
    CScriptBuilder builder;
    if (builder.StartNewModule(m_engine, "plugin") < 0) {
      return fail(glacier::tr("Could not create the plugin module"));
    }

    builder.DefineWord("ORE_EDITOR");
    builder.DefineWord("HAS_ORE_CORE");
    builder.DefineWord("ORE_CORE_VERSION", "10000");
    if (builder.AddSectionFromMemory("ore.core", CORE_SCRIPT) < 0) {
      return fail(glacier::tr("Could not load the plugin API"));
    }

    builder.SetIncludeCallback(includeScript, this);
    if (source.empty() || builder.AddSectionFromMemory(section.c_str(), source.data(), static_cast<unsigned>(source.size())) < 0 || builder.BuildModule() < 0) {
      return m_diagnostics.hasErrors() ? false : fail(glacier::tr("Could not compile the plugin"));
    }

    auto* module = builder.GetModule();
    if (!validate(module, callbacks)) {
      return false;
    }

    if (output && module->SaveByteCode(output) < 0) {
      return fail(glacier::tr("Could not serialize the plugin bytecode"));
    }

    return true;
  }

  bool verify(Bytecode& output, const RegisterBindings& registerBindings) {
    if (!initialize(registerBindings)) {
      return false;
    }

    auto* module = m_engine->GetModule("plugin", asGM_ALWAYS_CREATE);
    if (!module || module->LoadByteCode(&output) < 0 || output.offset != output.bytes.size()) {
      return fail(glacier::tr("Could not reload the compiled plugin bytecode"));
    }

    return validate(module, nullptr);
  }

  bool build(std::string_view source, const RegisterBindings& registerBindings, const Callbacks* callbacks = nullptr) {
    if (!compile(source, m_section, registerBindings, callbacks)) {
      return false;
    }

    auto* module = m_engine->GetModule("plugin", asGM_ONLY_IF_EXISTS);
    m_context = m_engine->CreateContext();
    if (!m_context || m_context->SetLineCallback(asFUNCTION(checkDeadline), &m_deadline, asCALL_CDECL) < 0) {
      return fail(glacier::tr("Could not create the plugin script context"));
    }

    if (!callbacks && !m_directory.empty()) {
      readTranslations("translations.json", true);
    }

    // Global initializers must run under the same time limit as buildUi and event callbacks.
    m_deadline = Clock::now() + std::chrono::milliseconds(250);
    if (module->ResetGlobalVars(m_context) < 0 || m_context->Prepare(m_entry) < 0) {
      return fail(glacier::tr("Could not initialize the plugin"));
    }

    m_childForm = callbacks != nullptr;
    m_building = true;
    bool built = execute();
    if (built && m_pluginType) {
      m_instance = static_cast<asIScriptObject*>(m_context->GetReturnObject());
      if (!m_instance) {
        return fail(glacier::tr("Could not create the plugin instance"));
      }

      m_instance->AddRef();
      m_loaded = built = lifecycle("void onLoad()");
    }

    m_building = false;
    if (!built || m_diagnostics.hasErrors()) {
      return false;
    }

    if (m_row) {
      return fail(glacier::tr("Unclosed ui::beginRow()"));
    }

    if (!m_loaded && m_json.empty() && m_items.empty() && m_commands.empty() && m_databaseTabs.empty() && m_fileExtensions.empty()) {
      return fail(glacier::tr("The plugin did not supply a layout"));
    }

    if (!m_commands.empty() || !m_databaseTabs.empty()) {
      m_script = source;
      m_bindings = registerBindings;
    }

    return true;
  }

  std::unique_ptr<Session> open(const Json& command, PluginUi& target) const {
    const auto it = m_commands.find(commandKey(command));
    if (it == m_commands.end()) {
      return {};
    }

    return openForm(it->second, target, &command);
  }

  [[nodiscard]] std::vector<std::string> fileExtensions() const {
    if (m_broken) {
      return {};
    }

    return m_fileExtensions;
  }

  [[nodiscard]] std::vector<DatabaseTab> databaseTabs() const {
    std::vector<DatabaseTab> tabs;
    if (!m_broken) {
      tabs.reserve(m_databaseTabs.size());
      for (const auto& tab : m_databaseTabs) {
        tabs.push_back(tab.info);
      }
    }

    return tabs;
  }

  std::unique_ptr<Session> openDatabaseTab(std::string_view id, PluginUi& target) const {
    const auto tab = std::ranges::find_if(m_databaseTabs, [id](const auto& entry) {
      return entry.info.id == id;
    });
    if (m_broken || tab == m_databaseTabs.end()) {
      target.m_diagnostics.error("{}", glacier::tr("Database tab is unavailable."));
      return {};
    }

    Callbacks callbacks{};
    callbacks.build = tab->build;
    return openForm(callbacks, target);
  }

  void watchTranslations() {
    if (!m_translate) {
      return;
    }

    m_translationChange = glacier::translations().changed.connectScoped([this] {
      if (m_panel.m_running || m_broken) {
        return;
      }

      m_panel.m_running = true;
      m_dispatching = true;
      if (m_context->Prepare(m_translate) < 0 || !execute()) {
        m_broken = true;
        m_diagnostics.error("{}", glacier::tr("Disabled onLanguageChanged after a script error"));
      }

      m_dispatching = false;
      m_panel.m_running = false;
    });
  }

  void applyImages() {
    for (const auto& [id, image] : m_images) {
      if (auto* button = dynamic_cast<glacier::PushButton*>(m_panel.view().widget(id))) {
        button->setIcon(image);
      } else {
        m_diagnostics.warning("{}", glacier::trFormat("Expected an image button named '{}'", id));
      }
    }
  }

  void cancelCommand() {
    if (m_apply) {
      m_broken = true;
    }
  }

  bool apply(Json& draft) {
    if (!m_apply || m_broken || commandKey(draft) != commandKey(m_original)) {
      return false;
    }

    m_draft = draft;
    m_applying = true;
    const bool success = m_context->Prepare(m_apply) >= 0 && execute();
    m_applying = false;
    if (!success) {
      m_broken = true;
    }

    const bool accepted = success && m_context->GetReturnByte() != 0;
    if (accepted) {
      draft = std::move(m_draft);
    }

    m_draft = nullptr;
    return accepted;
  }

  bool hasPanel() const {
    return !m_json.empty() || !m_items.empty();
  }

  std::string layout() {
    if (!m_json.empty()) {
      return std::move(m_json);
    }

    Json root{{"type", "VBox"}, {"children", std::move(m_items)}};
    return root.dump(2, ' ', false, Json::error_handler_t::replace);
  }

  void dispatch(glacier::JsonLayoutEvent event) {
    if (!m_handler) {
      return;
    }

    m_dispatching = true;
    if (m_context->Prepare(m_handler) < 0 || m_context->SetArgObject(0, &event.id) < 0 || m_context->SetArgObject(1, &event.action) < 0 || m_context->SetArgObject(2, &event.value) < 0 || !execute()) {
      // Stop dispatching to a broken handler until the developer reloads the plugin.
      m_handler = nullptr;
      m_broken = true;
      m_diagnostics.error("{}", glacier::trFormat("Disabled onUiEvent after handling '{}'", event.id));
    }

    m_dispatching = false;
  }

  bool lifecycle(const char* declaration) {
    if (!m_instance) {
      return false;
    }

    auto* method = m_pluginType->GetMethodByDecl(declaration);
    return method && m_context->Prepare(method) >= 0 && m_context->SetObject(m_instance) >= 0 && execute();
  }

  void project(bool opened) {
    if (m_loaded && m_opened != opened) {
      m_opened = opened;
      lifecycle(opened ? "void onProjectOpened()" : "void onProjectClosed()");
    }
  }

  glacier::Image actionImage(std::string_view path) {
    if (const auto it = m_actionImages.find(path); it != m_actionImages.end()) {
      return it->second;
    }

    auto image = PluginImages::load(m_directory, path, m_diagnostics);
    if (image.isNull()) {
      return {};
    }

    const auto pixels = m_pixels + image.width() * image.height();
    if (pixels > 16 * 1024 * 1024 || m_actionImages.size() + m_images.size() >= 1024) {
      fail(glacier::tr("Plugin image budget exceeded"));
      return {};
    }

    m_pixels = pixels;
    m_actionImages.emplace(path, image);
    return image;
  }

  std::vector<Action> actions() {
    std::vector<Action> result;
    for (const auto& action : m_actions) {
      auto& item = result.emplace_back(action.item);
      if (action.condition && m_context->Prepare(action.condition) >= 0 && execute()) {
        item.checked = m_context->GetReturnByte() != 0;
      }
    }

    return result;
  }

  bool trigger(std::string_view id) {
    for (const auto& action : m_actions) {
      if (action.item.id == id) {
        return m_context->Prepare(action.callback) >= 0 && execute();
      }
    }

    return false;
  }

  bool generateDungeon(int width, int height, const editor::DungeonGenerator::Options& options, std::vector<int>& tiles) {
    if (width < editor::DungeonGenerator::MIN_WIDTH || height < editor::DungeonGenerator::MIN_HEIGHT || width > rpgm::mapData::STANDARD_SIDE || height > rpgm::mapData::STANDARD_SIDE) {
      return fail(glacier::tr("Invalid dungeon dimensions."));
    }

    const auto* module = m_engine->GetModule("plugin", asGM_ONLY_IF_EXISTS);
    auto* function = module != nullptr ? module->GetFunctionByDecl("array<int>@ generateDungeon(int, int, bool, bool, bool, int, int, int, uint)") : nullptr;
    if (function == nullptr || m_context->Prepare(function) < 0 || m_context->SetArgDWord(0, width) < 0 || m_context->SetArgDWord(1, height) < 0 ||
        m_context->SetArgByte(2, static_cast<asBYTE>(options.maze)) < 0 || m_context->SetArgByte(3, static_cast<asBYTE>(options.margins)) < 0 ||
        m_context->SetArgByte(4, static_cast<asBYTE>(options.wide)) < 0 || m_context->SetArgDWord(5, options.roofTile) < 0 || m_context->SetArgDWord(6, options.wallTile) < 0 ||
        m_context->SetArgDWord(7, options.floorTile) < 0 || m_context->SetArgDWord(8, options.seed) < 0) {
      return fail(glacier::tr("Could not call generateDungeon in the plugin."));
    }

    // The full map can contain 65,536 cells. Bound this explicit operation separately from UI callbacks.
    if (!execute(std::chrono::seconds(2)) || m_diagnostics.hasErrors()) {
      return false;
    }

    // The context owns the array until its next call. Validate before copying anything to the host.
    auto* result = static_cast<CScriptArray*>(m_context->GetReturnObject());
    if (result == nullptr || result->GetSize() != static_cast<asUINT>(width * height)) {
      return fail(glacier::tr("The dungeon generator returned an invalid map size."));
    }

    const std::span<const int> cells(static_cast<const int*>(result->GetBuffer()), result->GetSize());
    bool hasFloor = false;
    for (const int tile : cells) {
      if (tile == options.floorTile) {
        hasFloor = true;
      } else if (tile != TileHelper::TILE_ID_A5 && tile != options.wallTile && tile != options.roofTile) {
        return fail(glacier::tr("The dungeon generator returned an unexpected tile."));
      }
    }

    if (!hasFloor) {
      return fail(glacier::tr("The dungeon generator did not create a floor."));
    }

    tiles.assign(cells.begin(), cells.end());
    return true;
  }

  std::vector<std::string> mapTools() const {
    return m_tools.ids();
  }

  bool describeTool(std::string_view id, PluginMapTools::Tool& tool) {
    m_deadline = Clock::now() + std::chrono::milliseconds(250);
    return m_tools.describe(m_context, id, tool);
  }

  bool stroke(std::string_view id, PluginMapTools::Phase phase, PluginMapTools::Stroke& stroke) {
    m_deadline = Clock::now() + std::chrono::milliseconds(250);
    return m_tools.invoke(m_context, id, phase, stroke);
  }

private:
  struct TabBuilder {
    DatabaseTab info;
    std::string build;
  };

  std::unique_ptr<Session> openForm(const Callbacks& callbacks, PluginUi& target, const Json* command = nullptr) const {
    auto session = std::make_unique<Session>(target, m_directory, m_project);
    if (command != nullptr) {
      session->m_original = *command;
    }

    session->m_translations = m_translations;
    session->m_section = m_section;
    if (!session->build(m_script, m_bindings, &callbacks)) {
      return {};
    }

    return session;
  }

  void registerFileExtension(const std::string& suffix) {
    if (!m_building || m_childForm) {
      fail(glacier::tr("Register file extensions only in buildUi or onLoad."));
      return;
    }

    constexpr std::size_t maxLength = 16;
    if (!suffix.starts_with('.') || suffix.size() < 2 || suffix.size() > maxLength + 1) {
      fail(glacier::tr("A file extension needs a dot followed by 1 to 16 letters or digits."));
      return;
    }

    auto extension = suffix;
    for (std::size_t index = 1; index < extension.size(); ++index) {
      auto& letter = extension.at(index);
      if (letter >= 'A' && letter <= 'Z') {
        letter = static_cast<char>(letter - 'A' + 'a');
      } else if ((letter < 'a' || letter > 'z') && (letter < '0' || letter > '9')) {
        fail(glacier::tr("Use only ASCII letters and digits after the dot."));
        return;
      }
    }

    if (!std::ranges::contains(m_fileExtensions, extension)) {
      m_fileExtensions.push_back(std::move(extension));
    }
  }

  void registerDatabaseTab(const std::string& id, const std::string& title, const std::string& build) {
    const auto valid = [](const std::string& text) {
      return text.find_first_not_of(WHITESPACE) != std::string::npos && text.find_first_of("\r\n\0", 0, 3) == std::string::npos;
    };

    if (!m_building || m_childForm) {
      fail(glacier::tr("Register database tabs only in buildUi or onLoad."));
      return;
    }

    if (!valid(id) || !valid(title) || !valid(build)) {
      fail(glacier::tr("A database tab needs an ID, title and builder name."));
      return;
    }

    if (std::ranges::any_of(m_databaseTabs, [&](const auto& tab) {
          return tab.info.id == id;
        })) {
      fail(glacier::trFormat("Duplicate database tab ID: {}", id));
      return;
    }

    const auto* module = m_entry->GetModule();
    if (module == nullptr || module->GetFunctionByDecl(std::format("void {}()", build).c_str()) == nullptr) {
      fail(glacier::trFormat("Expected database tab builder void {}()", build));
      return;
    }

    m_databaseTabs.push_back({.info = {.id = id, .title = title}, .build = build});
  }

  struct ToolbarAction {
    Action item;
    asIScriptFunction* callback;
    asIScriptFunction* condition;
  };

  void addToolbarAction(const std::string& id, const std::string& icon, const std::string& label, const std::string& description, asIScriptFunction* callback, asIScriptFunction* condition) {
    if (!m_building || id.empty() || !callback || std::ranges::any_of(m_actions, [&](const auto& action) {
          return action.item.id == id;
        })) {
      fail(glacier::tr("Invalid or duplicate toolbar action"));
      return;
    }

    callback->AddRef();
    if (condition) {
      condition->AddRef();
    }

    m_actions.push_back({{id, icon, label, description}, callback, condition});
  }

  void info(const std::string& message) {
    if (m_panel.m_log) {
      m_panel.m_log(message);
    } else {
      m_diagnostics.info("{}", message);
    }
  }

  // Missing optional files can be handled by the script without invalidating its layout.
  bool loadTranslations(const std::string& path) {
    return readTranslations(path, false);
  }

  bool readTranslations(const std::string& path, bool optional) {
    glacier::DiagnosticBag diagnostics([this](const auto& entry) {
      m_diagnostics.warning("{}", entry.message);
    });

    return m_translations.load(m_directory, path, diagnostics, optional);
  }

  std::string readPlugin(const std::string& name) {
    std::string bytes;
    glacier::DiagnosticBag diagnostics([this](const auto& entry) {
      m_diagnostics.warning("{}", entry.message);
    });

    m_pluginRead = PluginFiles::read(m_directory, name, bytes, diagnostics);
    return bytes;
  }

  std::string readProject(const std::string& name) {
    std::string bytes;
    glacier::DiagnosticBag diagnostics([this](const auto& entry) {
      m_diagnostics.warning("{}", entry.message);
    });

    m_projectRead = PluginFiles::readProject(m_project ? m_project() : std::filesystem::path{}, name, bytes, diagnostics);
    return bytes;
  }

  bool pluginReadSucceeded() const {
    return m_pluginRead;
  }

  bool projectReadSucceeded() const {
    return m_projectRead;
  }

  // Store images separately so external layouts and designer edits can reuse them.
  bool setImage(const std::string& id, const std::string& path) {
    if ((!m_building && !m_dispatching) || id.empty() || id.size() > 1024) {
      return false;
    }

    auto* button = m_dispatching ? dynamic_cast<glacier::PushButton*>(m_panel.view().widget(id)) : nullptr;
    if (m_dispatching && !button) {
      return false;
    }

    auto image = PluginImages::load(m_directory, path, m_diagnostics);
    if (image.isNull()) {
      return false;
    }

    const auto old = m_images.find(id);
    const auto pixels = m_pixels + image.width() * image.height() - (old == m_images.end() ? 0 : old->second.width() * old->second.height());
    if (pixels > 16 * 1024 * 1024 || (old == m_images.end() && m_images.size() + m_actionImages.size() >= 1024)) {
      return fail(glacier::tr("Plugin image budget exceeded"));
    }

    m_pixels = pixels;
    if (button) {
      button->setIcon(image);
    }

    m_images.insert_or_assign(id, std::move(image));
    return true;
  }

  void imageButton(const std::string& id, const std::string& text, const std::string& path) {
    if (!m_building || id.empty()) {
      fail(glacier::tr("An image button requires a control id in buildUi"));
      return;
    }

    button(id, text);
    setImage(id, path);
  }

  void registerCommand(Command key, const std::string& build, const std::string& apply) {
    if (!m_building || m_childForm || key.second.empty() || build.empty() || apply.empty() || build.contains('\0') || apply.contains('\0')) {
      fail(glacier::tr("Register named command callbacks only in buildUi"));
      return;
    }

    if (m_commands.size() >= 1024) {
      fail(glacier::tr("Plugin command editor registration limit exceeded"));
      return;
    }

    if (!m_commands.emplace(std::move(key), Callbacks{build, apply}).second) {
      fail(glacier::tr("Duplicate command editor registration"));
    }
  }

  void registerMvCommand(const std::string& token, const std::string& build, const std::string& apply) {
    if (token.find_first_of(WHITESPACE) != std::string::npos) {
      fail(glacier::tr("Expected a single MV command token"));
    } else {
      registerCommand({"", token}, build, apply);
    }
  }

  void registerMzCommand(const std::string& plugin, const std::string& command, const std::string& build, const std::string& apply) {
    if (plugin.empty()) {
      fail(glacier::tr("Expected an MZ plugin identifier"));
    } else {
      registerCommand({plugin, command}, build, apply);
    }
  }

  std::string argument(const std::string& key) const {
    if (!m_apply) {
      return {};
    }

    const auto& args = (m_applying ? m_draft : m_original)["parameters"];
    if (m_original["code"] == 356) {
      const auto& line = args[0].get_ref<const std::string&>();
      const auto start = line.find_first_of(WHITESPACE);
      return key.empty() && start != std::string::npos ? line.substr(start + 1) : std::string{};
    }

    const auto it = args[3].find(key);
    return it != args[3].end() && it->is_string() ? it->get<std::string>() : std::string{};
  }

  bool setArgument(const std::string& key, const std::string& value) {
    if (!m_applying) {
      return false;
    }

    auto& args = m_draft["parameters"];
    if (m_draft["code"] == 356) {
      if (!key.empty()) {
        return false;
      }

      auto& line = args[0].get_ref<std::string&>();
      const auto start = line.find_first_of(WHITESPACE);
      if (start != std::string::npos) {
        line.replace(start + 1, std::string::npos, value);
      } else if (!value.empty()) {
        line += " " + value;
      }
    } else {
      if (args[3].contains(key) && !args[3][key].is_string()) {
        return false;
      }

      args[3][key] = value;
    }

    return true;
  }

  bool fail(std::string_view message) {
    if (m_context && m_context->GetState() == asEXECUTION_ACTIVE) {
      m_context->Abort();
    }

    m_diagnostics.error("{}", message);
    return false;
  }

  bool execute(std::chrono::milliseconds limit = std::chrono::milliseconds(250)) {
    m_deadline = Clock::now() + limit;
    const int status = m_context->Execute();
    if (status == asEXECUTION_FINISHED) {
      return true;
    }

    if (status == asEXECUTION_ABORTED) {
      return fail(glacier::tr("Plugin exceeded the execution time limit"));
    }

    const auto* message = m_context->GetExceptionString();
    m_diagnostics.error("{}", glacier::trFormat("Plugin stopped at line {} ({})", m_context->GetExceptionLineNumber(), message ? message : glacier::tr("execution failed")));
    return false;
  }

  void load(const std::string& json) {
    if (!m_building || !m_json.empty() || !m_items.empty() || json.empty()) {
      fail(glacier::tr("Use ui::load once in buildUi or construct the layout with controls"));
      return;
    }

    m_json = json;
  }

  bool canAppend() {
    if (!m_building || !m_json.empty()) {
      return fail(glacier::tr("Controls can only be added during an imperative buildUi"));
    }

    if (++m_nodes > 1024) {
      return fail(glacier::tr("Plugin layout exceeds the control limit"));
    }

    return true;
  }

  void beginRow() {
    if (m_row) {
      fail(glacier::tr("Close the current row before starting another"));
      return;
    }

    if (canAppend()) {
      m_items.push_back({{"type", "HBox"}, {"children", Json::array()}});
      m_row = true;
    }
  }

  void endRow() {
    if (!m_row) {
      fail(glacier::tr("ui::endRow without ui::beginRow"));
    }

    m_row = false;
  }

  void append(Json control) {
    if (canAppend()) {
      auto& items = m_row ? m_items.back()["children"] : m_items;
      items.push_back(std::move(control));
    }
  }

  void label(const std::string& id, const std::string& text) {
    append({{"type", "Label"}, {"id", id}, {"text", text}});
  }

  void button(const std::string& id, const std::string& text) {
    append({{"type", "PushButton"}, {"id", id}, {"text", text}});
  }

  void checkBox(const std::string& id, const std::string& text, bool checked) {
    append({{"type", "CheckBox"}, {"id", id}, {"text", text}, {"checked", checked}});
  }

  void lineEdit(const std::string& id, const std::string& text) {
    append({{"type", "LineEdit"}, {"id", id}, {"text", text}});
  }

  std::string value(const std::string& id) const {
    return m_dispatching || m_applying ? m_panel.view().value(id) : std::string{};
  }

  bool setValue(const std::string& id, const std::string& value) {
    return m_dispatching && m_panel.view().setValue(id, value);
  }

  PluginMapTools m_tools;
  std::vector<ToolbarAction> m_actions;
  asITypeInfo* m_pluginType{};
  asIScriptObject* m_instance{};
  bool m_loaded{};
  bool m_opened{};
  PluginUi& m_panel;
  glacier::DiagnosticBag& m_diagnostics;
  std::filesystem::path m_directory;
  bool m_offline{};
  unsigned m_includeDepth{};
  std::string m_section = "plugin";
  ProjectRoot m_project;
  PluginTranslations m_translations;
  asIScriptFunction* m_translate{};
  glacier::ScopedConnection m_translationChange;
  bool m_pluginRead{};
  bool m_projectRead{};
  std::map<std::string, glacier::Image> m_images;
  std::map<std::string, glacier::Image, std::less<>> m_actionImages;
  size_t m_pixels{};
  asIScriptEngine* m_engine{};
  asIScriptContext* m_context{};
  asIScriptFunction* m_entry{};
  asIScriptFunction* m_handler{};
  asIScriptFunction* m_apply{};
  std::map<Command, Callbacks> m_commands;
  std::vector<std::string> m_fileExtensions;
  std::vector<TabBuilder> m_databaseTabs;
  bool m_childForm{};
  std::string m_script;
  RegisterBindings m_bindings;
  Json m_original;
  Json m_draft;
  bool m_applying{};
  bool m_broken{};
  Clock::time_point m_deadline{};
  std::string m_json;
  Json m_items = Json::array();
  unsigned m_nodes{};
  bool m_row{};
  bool m_dispatching{};
  bool m_building{};
};

PluginUi::PluginUi(glacier::Widget* parent)
: Widget(parent, "PluginUi")
, m_view(emplaceChild<glacier::JsonLayout>()) {
  m_view->action.connect([this](const glacier::JsonLayoutEvent& event) {
    if (!m_session || m_running) {
      return;
    }

    m_running = true;
    m_session->dispatch(event);
    m_running = false;
  });
}

std::vector<std::string> PluginUi::mapTools() const {
  return m_session ? m_session->mapTools() : std::vector<std::string>{};
}

bool PluginUi::describeTool(std::string_view id, PluginMapTools::Tool& tool) {
  if (!m_session || m_running) {
    return {};
  }

  m_running = true;
  auto result = m_session->describeTool(id, tool);
  m_running = false;
  return result;
}

bool PluginUi::stroke(std::string_view id, PluginMapTools::Phase phase, PluginMapTools::Stroke& stroke) {
  if (!m_session || m_running) {
    return {};
  }

  m_running = true;
  auto result = m_session->stroke(id, phase, stroke);
  m_running = false;
  return result;
}

bool PluginUi::generateDungeon(int width, int height, const editor::DungeonGenerator::Options& options, std::vector<int>& tiles) {
  if (!m_session || m_running) {
    return false;
  }

  m_diagnostics.clear();
  m_running = true;
  const bool result = m_session->generateDungeon(width, height, options, tiles);
  m_running = false;
  return result;
}

glacier::Image PluginUi::actionImage(std::string_view path) {
  return m_session ? m_session->actionImage(path) : glacier::Image{};
}

std::vector<PluginUi::Action> PluginUi::actions() {
  if (!m_session || m_running) {
    return {};
  }

  m_running = true;
  auto result = m_session->actions();
  m_running = false;
  return result;
}

bool PluginUi::trigger(std::string_view id) {
  if (!m_session || m_running) {
    return {};
  }

  m_running = true;
  auto result = m_session->trigger(id);
  m_running = false;
  return result;
}

void PluginUi::projectOpened() {
  if (!m_session || m_running) {
    return;
  }

  m_running = true;
  m_session->project(true);
  m_running = false;
}

void PluginUi::projectClosed() {
  if (!m_session || m_running) {
    return;
  }

  m_running = true;
  m_session->project(false);
  m_running = false;
}

void PluginUi::drawPlugin() {
  if (!m_session || m_running) {
    return;
  }

  m_running = true;
  m_session->lifecycle("void onDraw()");
  m_running = false;
}

glacier::ScriptTypeResolver PluginUi::typeResolver(RegisterBindings registerBindings) {
  return [bindings = std::move(registerBindings), types = std::optional<ScriptTypes>{}](std::string_view source, size_t cursor) mutable {
    if (!types) {
      // Capture once, after the editor host is fully constructed. No module,
      // compiler, user include path or script context participates in queries.
      PluginUi panel;
      Session session(panel, {}, {});
      types.emplace(session.initialize(bindings) ? session.types() : ScriptTypes{});
      bindings = {};
    }

    return types->resolve(source, cursor);
  };
}

PluginUi::~PluginUi() {
  m_running = true;
  m_session.reset();
}

std::filesystem::path PluginUi::directoryForScript(const std::filesystem::path& file) {
  if (file.empty()) {
    return {};
  }

  std::error_code error;
  const auto path = std::filesystem::absolute(file, error);
  if (error) {
    return {};
  }

  const auto normalized = path.lexically_normal();
  const auto parent = normalized.parent_path();
  const auto directory = parent.filename() == "src" && parent.parent_path().parent_path().filename() == "plugins" ? parent.parent_path() : parent;
  const auto resolved = std::filesystem::canonical(directory, error);
  if (error || (resolved != directory && !PluginPaths::installed(directory.parent_path()))) {
    return {};
  }

  const auto script = std::filesystem::canonical(normalized, error);
  return !error && script == resolved / normalized.lexically_relative(directory) ? directory : std::filesystem::path{};
}

static std::string sourceSection(const std::filesystem::path& directory, const std::filesystem::path& file) {
  if (file.empty()) {
    return "plugin";
  }

  if (directory.empty()) {
    return file.filename().generic_string();
  }

  std::error_code error;
  const auto path = std::filesystem::absolute(file, error);
  return error ? "plugin" : path.lexically_normal().lexically_relative(directory).generic_string();
}

bool PluginUi::compileScript(std::string_view source, const std::string& section, std::string& bytecode, const RegisterBindings& registerBindings) {
  if (m_running) {
    return false;
  }

  m_running = true;
  m_diagnostics.clear();
  Bytecode stream;
  bool ok;
  {
    const std::filesystem::path file(section);
    const auto directory = directoryForScript(file);
    Session compiler(*this, directory, {});
    ok = compiler.compile(source, sourceSection(directory, file), registerBindings, nullptr, &stream);
  }

  if (ok) {
    Session verifier(*this, {}, {});
    ok = verifier.verify(stream, registerBindings);
  }

  if (ok) {
    bytecode = std::move(stream.bytes);
  }

  m_running = false;
  return ok;
}

bool PluginUi::loadScript(std::string_view source, const RegisterBindings& registerBindings, const std::filesystem::path& pluginDirectory, const std::filesystem::path& sourceFile) {
  if (m_running) {
    return false;
  }

  m_diagnostics.clear();
  m_running = true;
  auto next = std::make_unique<Session>(*this, pluginDirectory, m_projectRoot);
  next->setSection(sourceSection(pluginDirectory, sourceFile));
  if (!next->build(source, registerBindings)) {
    next.reset();
  }

  return install(std::move(next));
}

std::vector<std::string> PluginUi::fileExtensions() const {
  if (!m_session || m_running) {
    return {};
  }

  return m_session->fileExtensions();
}

std::vector<PluginUi::DatabaseTab> PluginUi::databaseTabs() const {
  if (!m_session || m_running) {
    return {};
  }

  return m_session->databaseTabs();
}

bool PluginUi::openDatabaseTab(std::string_view id, PluginUi& target) const {
  if (!m_session || m_running || target.m_running || this == &target) {
    return false;
  }

  m_running = true;
  target.m_running = true;
  target.m_diagnostics.clear();
  const bool loaded = target.install(m_session->openDatabaseTab(id, target));
  m_running = false;
  return loaded;
}

void PluginUi::cancelCommandEditor() noexcept {
  if (m_session) {
    m_session->cancelCommand();
  }
}

bool PluginUi::openCommandEditor(const Json& command, PluginUi& target) const {
  if (m_running || target.m_running || this == &target) {
    return false;
  }

  m_running = true;
  target.m_running = true;
  target.m_diagnostics.clear();
  target.cancelCommandEditor();

  const bool result = target.install(m_session ? m_session->open(command, target) : nullptr);
  m_running = false;
  return result;
}

bool PluginUi::applyCommandEditor(Json& draft) const {
  if (!m_session || m_running) {
    return false;
  }

  m_running = true;
  const bool result = m_session->apply(draft);
  m_running = false;
  return result;
}

bool PluginUi::install(std::unique_ptr<Session> next) {
  bool loaded = false;
  if (next) {
    const bool hasPanel = next->hasPanel();
    auto json = next->layout();
    loaded = m_view->load(json, m_diagnostics);
    if (loaded) {
      m_session = std::move(next);
      ++m_revision;
      m_session->watchTranslations();
      m_session->applyImages();
      m_source = hasPanel ? std::move(json) : std::string{};
      if (isEditing()) {
        m_editor->setSource(m_source);
      }
    }
  }

  next.reset();
  m_running = false;
  return loaded;
}

bool PluginUi::loadLayout(std::string_view json) {
  if (m_running) {
    return false;
  }

  m_diagnostics.clear();
  if (!m_view->load(json, m_diagnostics)) {
    return false;
  }

  if (m_session) {
    m_session->applyImages();
  }

  m_source = json;
  if (isEditing()) {
    m_editor->setSource(m_source);
  }

  return true;
}

glacier::LayoutEditor& PluginUi::editor() {
  if (!m_editor) {
    m_editor = emplaceChild<glacier::LayoutEditor>();
    m_editor->setVisible(false);
    m_editor->setGeometry(contentsRect());
  }

  return *m_editor;
}

bool PluginUi::isEditing() const {
  return m_editor && m_editor->isVisible();
}

bool PluginUi::setEditing(bool editing) {
  if (m_running) {
    return false;
  }

  if (isEditing() == editing) {
    return true;
  }

  if (editing) {
    if (!m_source.empty()) {
      editor().setSource(m_source);
    }
  } else {
    m_diagnostics.clear();
    if (!m_view->load(m_editor->source(), m_diagnostics)) {
      return false;
    }

    if (m_session) {
      m_session->applyImages();
    }

    m_source = m_editor->source();
  }

  editor().setVisible(editing);
  m_view->setVisible(!editing);
  return true;
}

std::string_view PluginUi::source() const {
  return isEditing() ? m_editor->source() : m_source;
}

void PluginUi::setGeometry(const glacier::Rect& rect) {
  Widget::setGeometry(rect);
  m_view->setGeometry(contentsRect());
  if (m_editor) {
    m_editor->setGeometry(contentsRect());
  }
}

bool PluginUi::handleEvent(const glacier::render::InputEvent& event) {
  if (!isVisible() || !isEnabled() || m_running) {
    return false;
  }

  return isEditing() ? m_editor->handleEvent(event) : m_view->handleEvent(event);
}
} // namespace ore::script
