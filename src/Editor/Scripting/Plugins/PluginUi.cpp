#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "Database/EventCode.hpp"
#include "Database/MapData.hpp"
#include "Database/TileHelper.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <angelscript.h>
#include <cstddef>
#include <filesystem>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <span>
#include <string>
#include <string_view>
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
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "Editor/Scripting/Plugins/PIXIShim.hpp"
#include "EffectsScript.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/render/ImageEffect.hpp"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <scriptarray/scriptarray.h>
#include <scriptbuilder/scriptbuilder.h>
#include <scriptdictionary/scriptdictionary.h>
#include <scriptstdstring/scriptstdstring.h>
#include <set>

namespace ore::script {
template <>
struct Type<CommandEngine> {
  static constexpr auto NAME = "ui::CommandEngine";
};

template <>
struct Type<CScriptDictionary> {
  static constexpr auto NAME = "dictionary";
};

namespace {
using Json = nlohmann::ordered_json;
using Clock = std::chrono::steady_clock;

constexpr int MAX_SHADER_ATTEMPTS = 8;
constexpr std::size_t MAX_SHADER_PATH = 4096;
constexpr std::size_t MAX_SHADER_TARGET = 1024;
constexpr std::size_t MAX_UNIFORM_NAME = 64;
constexpr asUINT MAX_UNIFORMS = 32;
constexpr asUINT MIN_VECTOR_SIZE = 2;
constexpr asUINT MAX_VECTOR_SIZE = 4;
constexpr unsigned PIXI_MV = 4;
constexpr unsigned PIXI_MZ = 5;

// Dictionary scalar overloads store integer and floating values as int64
// and double. Never invoke a script conversion or follow an object handle.
Json uniformValue(const CScriptDictionary::CIterator& item, int vectorType) {
  const auto type = item.GetTypeId();
  if (type == asTYPEID_BOOL) {
    bool value{};
    if (item.GetValue(&value, type)) {
      return value;
    }
  } else if (type == asTYPEID_INT64) {
    asINT64 value{};
    if (item.GetValue(value)) {
      return value;
    }
  } else if (type == asTYPEID_DOUBLE) {
    double value{};
    if (item.GetValue(value)) {
      return value;
    }
  } else if (vectorType >= 0 && type == vectorType) {
    const auto* vector = static_cast<const CScriptArray*>(item.GetAddressOfValue());
    if (vector != nullptr && vector->GetElementTypeId() == asTYPEID_FLOAT && vector->GetSize() >= MIN_VECTOR_SIZE && vector->GetSize() <= MAX_VECTOR_SIZE) {
      auto result = Json::array();
      for (asUINT index = 0; index < vector->GetSize(); ++index) {
        result.push_back(*static_cast<const float*>(vector->At(index)));
      }

      return result;
    }
  }

  return nullptr;
}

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
  CommandRegistration registration;
  bool requiresResult{};
  bool available{};
};

constexpr int MV_COMMAND = magic_enum::enum_integer(EventCode::Plugin_Command_del_MV);
constexpr int MZ_COMMAND = magic_enum::enum_integer(EventCode::Plugin_Command_del_MZ);
constexpr size_t REGISTRATION_LIMIT = 1024;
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
  if (command.at("code") == MV_COMMAND) {
    return {"", name.substr(0, name.find_first_of(WHITESPACE))};
  }

  if (command.at("code") == MZ_COMMAND && !name.empty() && args.size() >= 4 && args.at(1).is_string() && args.at(3).is_object()) {
    return {name, args.at(1).get<std::string>()};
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

bool CommandRegistration::matches(const Json& item) const {
  const auto [owner, token] = commandKey(item);
  if (token.empty() || token != command) {
    return false;
  }

  return owner.empty() ? supports(CommandEngine::MV) : supports(CommandEngine::MZ) && owner == plugin;
}

Json CommandRegistration::draft(const Json& item, CommandEngine engine) const {
  if (!supports(engine)) {
    return nullptr;
  }

  const bool mz = engine == CommandEngine::MZ;
  const int code = mz ? MZ_COMMAND : MV_COMMAND;
  if (matches(item) && item.at("code") == code) {
    return item;
  }

  auto result = item.is_object() ? item : Json::object();
  result.update(Json{{"code", code}, {"parameters", mz ? Json::array({plugin, command, name, Json::object()}) : Json::array({command})}});
  return result;
}

// Child modules own their script state. Their permission to call the host
// ends when the source plugin is stopped or successfully replaced.
struct CommandSource {};

class PluginUi::Session {
public:
  Session(PluginUi& panel, std::filesystem::path directory, ProjectRoot project, ShaderBackend shaders = {})
  : m_panel(panel)
  , m_diagnostics(panel.diagnostics())
  , m_directory(std::move(directory))
  , m_project(std::move(project))
  , m_shaderBackend(shaders) {}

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
        .method("registerShader", *this, &Session::registerShader)
        .method("registerPixiFilter", *this, &Session::registerPixiFilter)
        .method("setImageEffect", *this, &Session::setImageEffect)
        .method("shaderError", *this, &Session::shaderError)
        .enumeration<CommandEngine>("CommandEngine", {{"None", CommandEngine::None}, {"MV", CommandEngine::MV}, {"MZ", CommandEngine::MZ}, {"Both", CommandEngine::Both}})
        .method("registerCommand", *this, &Session::registerEditor)
        .method("commandEngine", *this, &Session::commandEngine)
        .method("finishCommand", *this, &Session::finishLine)
        .method("finishCommand", *this, &Session::finishProperties)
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
      m_requiresResult = callbacks->requiresResult;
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
    // This identifier resolves to the same bundled library during a live
    // load, offline compilation and command-editor builds.
    if (std::string_view(name) == "ore.effects") {
      return builder->AddSectionFromMemory(":/assets/plugins/ore.effects/src/main.as", EFFECTS_SCRIPT);
    }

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
    builder.DefineWord("HAS_ORE_EFFECTS");
    builder.DefineWord("ORE_EFFECTS_VERSION", "10000");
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

  [[nodiscard]] std::vector<CommandRegistration> commandEditors(CommandEngine engine) const {
    std::vector<CommandRegistration> result;
    if (m_broken) {
      return result;
    }

    for (const auto& [key, editor] : m_commands) {
      if (editor.available && key.first.empty() == (engine == CommandEngine::MV) && editor.registration.supports(engine)) {
        result.push_back(editor.registration);
      }
    }

    return result;
  }

  [[nodiscard]] bool provides(const Command& key) const {
    const auto found = m_commands.find(key);
    return !m_broken && found != m_commands.end() && found->second.available;
  }

  void retireCommandEditors() {
    m_source.reset();
    m_commands.clear();
  }

  std::unique_ptr<Session> open(const Json& command, PluginUi& target) const {
    const auto it = m_commands.find(commandKey(command));
    if (m_broken || it == m_commands.end() || !it->second.available) {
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
      if (m_panel.m_running || !canDispatch()) {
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

  [[nodiscard]] bool canDispatch() const {
    return !m_broken && (m_apply == nullptr || !m_owner.expired());
  }

  void cancelCommand() noexcept {
    if (m_apply) {
      m_broken = true;
    }
  }

  bool apply(Json& draft) {
    if (!m_apply || m_broken || commandKey(draft) != commandKey(m_original)) {
      return false;
    }

    if (m_owner.expired()) {
      return fail(glacier::tr("The plugin stopped or reloaded. Use the standard editor or reopen the command."));
    }

    m_draft = draft;
    m_finalized = false;
    m_applying = true;
    const bool success = m_context->Prepare(m_apply) >= 0 && execute();
    m_applying = false;
    if (!success) {
      m_broken = true;
    }

    const bool accepted = success && !m_owner.expired() && m_context->GetReturnByte() != 0 && (!m_requiresResult || m_finalized);
    if (accepted) {
      draft = std::move(m_draft);
    }

    m_draft = nullptr;
    return accepted;
  }

  bool replaceLayout(std::string_view external) {
    // Validate the generated layout as before, but install only the final tree.
    if (hasPanel()) {
      glacier::JsonLayout check;
      if (!check.load(layout(), m_diagnostics)) {
        return false;
      }
    }

    if (external.empty()) {
      return fail(glacier::tr("The plugin layout is empty."));
    }

    m_json = external;
    return true;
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
    if (m_handler == nullptr || !canDispatch()) {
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
    auto session = std::make_unique<Session>(target, m_directory, m_project, m_shaderBackend);
    if (command != nullptr) {
      session->m_owner = callbacks.registration.source;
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

  using Effect = glacier::render::ImageEffect;

  bool rejectShader(std::string error) {
    m_shaderError = std::move(error);
    if (m_shaderWarnings < MAX_SHADER_ATTEMPTS) {
      ++m_shaderWarnings;
      m_diagnostics.warning("{}", m_shaderError);
    }

    return false;
  }

  struct RegisteredEffect {
    std::shared_ptr<const Effect> effect;
    unsigned width{};
    unsigned height{};

    [[nodiscard]] bool fits(const glacier::Image& image) const {
      return width == 0 || (width == image.width() && height == image.height());
    }
  };

  // Both shader APIs share one permission check, per-load attempt counter
  // and file reader. An unsuccessful read also consumes an attempt.
  bool readShader(const std::string& path, std::string& source) {
    if (!m_building || !m_shaderBackend) {
      return rejectShader(glacier::tr("Allow shaders for this installed plugin before registering an image effect in buildUi or onLoad."));
    }

    if (m_shaderAttempts >= MAX_SHADER_ATTEMPTS) {
      return rejectShader(glacier::tr("A plugin can register up to eight image shaders per load."));
    }

    ++m_shaderAttempts;
    if (path.size() > MAX_SHADER_PATH || !path.ends_with(".glsl")) {
      return rejectShader(glacier::tr("Choose a .glsl file inside the plugin folder."));
    }

    glacier::DiagnosticBag diagnostics;
    if (!PluginFiles::read(m_directory, path, source, diagnostics, Effect::MAX_SOURCE_BYTES)) {
      return rejectShader(diagnostics.lastError());
    }

    return true;
  }

  unsigned compileEffect(const auto& buildStage, const glacier::Image* image = nullptr) {
    std::string error;
    // Keep the script's execution budget independent of a cold compiler cache.
    const auto started = Clock::now();
    auto effect = buildStage(error);
    m_deadline += Clock::now() - started;
    if (!effect) {
      rejectShader(glacier::trFormat("Could not compile the plugin image shader. {}", error));
      return 0;
    }

    const auto handle = nextShaderHandle();
    if (handle == 0) {
      rejectShader(glacier::tr("The image shader handle limit was reached."));
      return 0;
    }

    m_shaderError.clear();
    m_effects.emplace(handle, RegisteredEffect{.effect = std::move(effect), .width = image ? image->width() : 0U, .height = image ? image->height() : 0U});
    return handle;
  }

  static unsigned nextShaderHandle() {
    // All compiler specializations and plugin sessions use the same sequence.
    static std::atomic<std::uint64_t> nextHandle{1};
    const auto handle = nextHandle.fetch_add(1, std::memory_order_relaxed);
    return handle <= std::numeric_limits<unsigned>::max() ? static_cast<unsigned>(handle) : 0U;
  }

  unsigned registerShader(const std::string& path) {
    std::string source;
    if (!readShader(path, source)) {
      return 0;
    }

    return compileEffect([&](std::string& error) {
      return Effect::compile(*m_shaderBackend, source, error);
    });
  }

  unsigned registerPixiFilter(const std::string& id, const std::string& path, unsigned profile, const CScriptDictionary& uniforms) {
    std::string source;
    if (!readShader(path, source)) {
      return 0;
    }

    if (profile != PIXI_MV && profile != PIXI_MZ) {
      rejectShader(glacier::tr("Choose the MV or MZ PIXI profile."));
      return 0;
    }

    const auto image = id.empty() || id.size() > MAX_SHADER_TARGET ? m_images.end() : m_images.find(id);
    if (image == m_images.end()) {
      rejectShader(glacier::tr("Create the plugin image button before preparing its PIXI filter."));
      return 0;
    }

    if (uniforms.GetSize() > MAX_UNIFORMS) {
      rejectShader(glacier::tr("A PIXI filter accepts up to 32 uniforms."));
      return 0;
    }

    const auto vectorType = m_engine->GetTypeIdByDecl("array<float>");
    auto values = Json::object();
    for (const auto& item : uniforms) {
      const auto& name = item.GetKey();
      if (name.empty() || name.size() > MAX_UNIFORM_NAME || name.contains('\0')) {
        rejectShader(glacier::tr("Use a PIXI uniform name of 1 to 64 characters."));
        return 0;
      }

      auto value = uniformValue(item, vectorType);
      if (value.is_null()) {
        rejectShader(glacier::trFormat("Supply a scalar or a two to four component vector for PIXI uniform '{}'.", name));
        return 0;
      }

      values.emplace(name, std::move(value));
    }

    using Shim = editor::PIXIShim;
    const auto version = profile == PIXI_MV ? Shim::Version::MV : Shim::Version::MZ;
    const auto& target = image->second;
    return compileEffect(
        [&](std::string& error) {
          return Shim::compile(*m_shaderBackend, version, source, static_cast<int>(target.width()), static_cast<int>(target.height()), values, error);
        },
        &target);
  }

  bool setImageEffect(const std::string& id, unsigned handle) {
    if ((!m_building && !m_dispatching) || id.empty() || id.size() > MAX_SHADER_TARGET) {
      return rejectShader(glacier::tr("Choose a plugin image button while building or updating this panel."));
    }

    const auto image = m_images.find(id);
    auto* button = m_dispatching ? dynamic_cast<glacier::PushButton*>(m_panel.view().widget(id)) : nullptr;
    if (image == m_images.end() || (m_dispatching && button == nullptr)) {
      return rejectShader(glacier::tr("Set the button image before applying a shader."));
    }

    std::shared_ptr<const Effect> effect;
    if (handle != 0) {
      const auto found = m_effects.find(handle);
      if (found == m_effects.end()) {
        return rejectShader(glacier::tr("The image shader handle is not valid for this plugin."));
      }

      if (!found->second.fits(image->second)) {
        return rejectShader(glacier::tr("The PIXI filter was prepared for a different image size."));
      }

      effect = found->second.effect;
      if (const auto error = effect->lastError(); !error.empty()) {
        return rejectShader(error);
      }
    }

    m_shaderError.clear();
    image->second = image->second.withEffect(std::move(effect));
    if (button != nullptr) {
      button->setIcon(image->second);
    }

    return true;
  }

  [[nodiscard]] std::string shaderError() const {
    if (!m_shaderError.empty()) {
      return m_shaderError;
    }

    for (const auto& item : m_effects) {
      if (const auto error = item.second.effect->lastError(); !error.empty()) {
        return error;
      }
    }

    return {};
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
    if (old != m_images.end() && old->second.effect()) {
      // PIXI captures frame dimensions at compile time. Keep ordinary effects
      // across replacements and drop an incompatible fixed-size filter.
      const auto found = std::ranges::find_if(m_effects, [&](const auto& entry) {
        return entry.second.effect == old->second.effect();
      });
      if (found != m_effects.end() && found->second.fits(image)) {
        image = image.withEffect(found->second.effect);
      }
    }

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

  void registerEditor(CommandEngine engines, const std::string& plugin, const std::string& command, const std::string& name, const std::string& build, const std::string& apply) {
    registerCommand({.engines = engines, .plugin = plugin, .command = command, .name = name, .source = {}}, build, apply, true);
  }

  void registerMvCommand(const std::string& token, const std::string& build, const std::string& apply) {
    registerCommand({.engines = CommandEngine::MV, .plugin = {}, .command = token, .name = token, .source = {}}, build, apply, false);
  }

  void registerMzCommand(const std::string& plugin, const std::string& command, const std::string& build, const std::string& apply) {
    registerCommand({.engines = CommandEngine::MZ, .plugin = plugin, .command = command, .name = command, .source = {}}, build, apply, false);
  }

  void registerCommand(const CommandRegistration& entry, const std::string& build, const std::string& apply, bool requiresResult) {
    const auto valid = [](const std::string& text) {
      return !text.empty() && text.find_first_of("\r\n\0", 0, 3) == std::string::npos;
    };
    if (!m_building || m_childForm || !valid(entry.command) || !valid(entry.name) || !valid(build) || !valid(apply)) {
      fail(glacier::tr("Register named command callbacks only in buildUi or onLoad."));
      return;
    }

    const bool mv = entry.supports(CommandEngine::MV);
    const bool mz = entry.supports(CommandEngine::MZ);
    if ((!mv && !mz) || (mz && !valid(entry.plugin)) || (mv && entry.command.find_first_of(WHITESPACE) != std::string::npos)) {
      fail(glacier::tr("Choose MV, MZ or both. MV needs a single command token and MZ needs a plugin ID."));
      return;
    }

    const Command mvKey{"", entry.command};
    const Command mzKey{entry.plugin, entry.command};
    if ((mv && m_commands.contains(mvKey)) || (mz && m_commands.contains(mzKey))) {
      fail(glacier::tr("Duplicate command editor registration"));
      return;
    }

    if (m_commands.size() + static_cast<size_t>(mv) + static_cast<size_t>(mz) > REGISTRATION_LIMIT) {
      fail(glacier::tr("Plugin command editor registration limit exceeded"));
      return;
    }

    const auto* module = m_entry->GetModule();
    const bool available =
        module != nullptr && module->GetFunctionByDecl(std::format("void {}()", build).c_str()) != nullptr && module->GetFunctionByDecl(std::format("bool {}()", apply).c_str()) != nullptr;
    if (requiresResult && !available) {
      fail(glacier::tr("A command editor needs a void builder and a bool save callback with no arguments."));
      return;
    }

    if (!m_source) {
      m_source = std::make_shared<CommandSource>();
    }

    Callbacks callbacks{.build = build, .apply = apply, .registration = entry, .requiresResult = requiresResult, .available = available};
    callbacks.registration.source = m_source;
    if (mv) {
      m_commands.emplace(mvKey, callbacks);
    }

    if (mz) {
      m_commands.emplace(mzKey, callbacks);
    }
  }

  [[nodiscard]] CommandEngine commandEngine() const {
    if (m_apply == nullptr) {
      return CommandEngine::None;
    }

    return m_original.at("code") == MV_COMMAND ? CommandEngine::MV : CommandEngine::MZ;
  }

  bool finishLine(const std::string& line) {
    if (!m_applying || m_finalized || commandEngine() != CommandEngine::MV || line.find_first_of("\r\n\0", 0, 3) != std::string::npos) {
      return false;
    }

    const auto token = line.substr(0, line.find_first_of(WHITESPACE));
    if (token != commandKey(m_original).second) {
      return false;
    }

    m_draft.at("parameters").at(0) = line;
    m_finalized = true;
    return true;
  }

  bool finishProperties(const CScriptDictionary& properties) {
    if (!m_applying || m_finalized || commandEngine() != CommandEngine::MZ) {
      return false;
    }

    // Dictionaries have no insertion order. Keep the existing argument order
    // and append new keys deterministically so saving twice gives the same file.
    auto& args = m_draft.at("parameters").at(3);
    std::map<std::string, std::string> updates;
    const int stringType = m_engine->GetTypeIdByDecl("string");
    for (auto it = properties.begin(); it != properties.end(); ++it) {
      const auto& key = it.GetKey();
      if (key.empty() || key.contains('\0') || it.GetTypeId() != stringType || (args.contains(key) && !args.at(key).is_string())) {
        return false;
      }

      std::string value;
      if (!it.GetValue(&value, stringType)) {
        return false;
      }

      updates.emplace(key, std::move(value));
    }

    for (const auto& [key, value] : updates) {
      args.update(Json{{key, value}});
    }

    m_finalized = true;
    return true;
  }

  std::string argument(const std::string& key) const {
    if (!m_apply) {
      return {};
    }

    const auto& args = (m_applying ? m_draft : m_original)["parameters"];
    if (m_original.at("code") == MV_COMMAND) {
      const auto& line = args[0].get_ref<const std::string&>();
      const auto start = line.find_first_of(WHITESPACE);
      return key.empty() && start != std::string::npos ? line.substr(start + 1) : std::string{};
    }

    const auto it = args[3].find(key);
    return it != args[3].end() && it->is_string() ? it->get<std::string>() : std::string{};
  }

  bool setArgument(const std::string& key, const std::string& value) {
    if (!m_applying || m_finalized || m_requiresResult) {
      return false;
    }

    auto& args = m_draft.at("parameters");
    if (m_draft.at("code") == MV_COMMAND) {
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
  ShaderBackend m_shaderBackend;
  std::map<unsigned, RegisteredEffect> m_effects;
  std::string m_shaderError;
  int m_shaderAttempts{};
  int m_shaderWarnings{};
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
  std::shared_ptr<CommandSource> m_source;
  std::weak_ptr<const CommandSource> m_owner;
  std::vector<std::string> m_fileExtensions;
  std::vector<TabBuilder> m_databaseTabs;
  bool m_childForm{};
  std::string m_script;
  RegisterBindings m_bindings;
  Json m_original;
  Json m_draft;
  bool m_applying{};
  bool m_requiresResult{};
  bool m_finalized{};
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

bool PluginUi::loadScript(std::string_view source, const RegisterBindings& registerBindings, const std::filesystem::path& pluginDirectory, const std::filesystem::path& sourceFile,
                          std::optional<std::string_view> layout, ShaderBackend shaders) {
  if (m_running) {
    return false;
  }

  m_diagnostics.clear();
  m_running = true;
  auto next = std::make_unique<Session>(*this, pluginDirectory, m_projectRoot, shaders);
  next->setSection(sourceSection(pluginDirectory, sourceFile));
  if (!next->build(source, registerBindings) || (layout && !next->replaceLayout(*layout))) {
    next.reset();
  }

  return install(std::move(next));
}

std::vector<CommandRegistration> PluginUi::commandEditors(CommandEngine engine) const {
  if (m_running || !m_session) {
    return {};
  }

  return m_session->commandEditors(engine);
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

CommandEditors CommandEditors::resolve(Providers providers) {
  return {
      .open =
          [providers](const Json& item, PluginUi& form) {
            const auto key = commandKey(item);
            for (const auto* runtime : providers()) {
              if (runtime && runtime->m_session && runtime->m_session->provides(key)) {
                // The chooser shows the first provider. A failed builder must not
                // silently invoke another plugin claiming the same command.
                return runtime->openCommandEditor(item, form);
              }
            }

            form.cancelCommandEditor();
            return false;
          },
      .list =
          [providers = std::move(providers)](CommandEngine engine) {
            std::vector<CommandRegistration> result;
            std::set<Command> seen;
            for (const auto* runtime : providers()) {
              if (!runtime) {
                continue;
              }

              for (auto& entry : runtime->commandEditors(engine)) {
                const auto owner = engine == CommandEngine::MV ? std::string{} : entry.plugin;
                if (seen.emplace(owner, entry.command).second) {
                  result.push_back(std::move(entry));
                }
              }
            }

            return result;
          },
  };
}

void PluginUi::retireCommandEditors() {
  if (m_session) {
    m_session->retireCommandEditors();
  }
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
