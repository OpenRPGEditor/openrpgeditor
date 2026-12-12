#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"

#include "Editor/App/Application.hpp"
#include "Editor/App/Managers/SettingsManager.hpp"
#include "Editor/App/Resources.hpp"
#include "Editor/Scripting/ScriptEngine.hpp"

#include "orei18n.hpp"

#include <angelscript.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <ranges>
#include <set>

namespace {
// What's kept for each plugin in the settings, by identifier
struct PluginState {
  bool enabled{true};
  bool compiled{false};
};

void to_json(nlohmann::ordered_json& json, const PluginState& state) {
  json = {
      {"enabled", state.enabled},
      {"compiled", state.compiled},
  };
}

void from_json(const nlohmann::ordered_json& json, PluginState& state) {
  state.enabled = json.value("enabled", state.enabled);
  state.compiled = json.value("compiled", state.compiled);
}

std::map<std::string, PluginState> pluginStates() { return SettingsManager::instance().getValue<std::map<std::string, PluginState>>("plugins", {}); }

// <ID>_VERSION: the identifier as HAS_<ID> spells it, with the version as major * 10000 + minor * 100 + patch
std::string versionWord(const std::string& identifier) { return availabilityWord(identifier).substr(4) + "_VERSION"; }
int versionNumber(const Version& version) { return version.major * 10000 + version.minor * 100 + version.patch; }
} // namespace

EditorPluginManager& EditorPluginManager::instance() {
  static EditorPluginManager pluginManager;
  return pluginManager;
}

EditorPluginManager::EditorPluginManager() {
  m_directory = std::filesystem::path(App::APP->userConfigPath()) / "plugins";
  m_builtInDirectory = App::Resources::resource_path("plugins");
  std::error_code error;
  std::filesystem::create_directories(m_directory, error);
  // Folders change with the files in them, and with the bytecode the manager saves: the files are what matter
  m_directoryMonitor.setWatchDirectory(m_directory.generic_string());
  m_directoryMonitor.fileAdded().connect<&EditorPluginManager::onPluginsChanged>(this);
  m_directoryMonitor.fileChanged().connect<&EditorPluginManager::onPluginsChanged>(this);
  m_directoryMonitor.fileDeleted().connect<&EditorPluginManager::onPluginsChanged>(this);
  m_directoryMonitor.start();
}

EditorPluginManager::~EditorPluginManager() {
  m_directoryMonitor.stop();
  shutdownAllPlugins();
}

bool EditorPluginManager::initialize() {
#if !ORE_DISABLE_SCRIPTING
  if (m_host) {
    return true;
  }
  m_host = std::make_unique<PluginHost>(ScriptEngine::instance().engine(), m_log);
  m_extensions = std::make_unique<PluginExtensions>(*m_host);
  m_debugger = std::make_unique<ScriptDebugger>(*m_host, m_log);
  m_host->setDebugHooks(m_debugger.get());
  // A paused script is shown in frames of its own, as it's paused in the middle of the editor's frame
  m_debugger->setPauseHandler([debugger = m_debugger.get()] {
    App::APP->runPausedFrames([debugger] { return debugger->isPaused(); }, [debugger] { debugger->drawPaused(); }, [debugger] { debugger->resume(ScriptDebugger::Action::Stop); });
  });
  m_debugger->setEnabled(developerMode());
  if (!registerBindings()) {
    return false;
  }
  // Loaded at the start of the first frame, once the editor is up
  m_reloadRequested = true;
  return true;
#else
  return false;
#endif
}

bool EditorPluginManager::registerBindings() {
  asIScriptEngine* engine = m_host->engine();
  // Bound to this manager's log and to the manager, rather than to globals: what a script logs goes to the plugin it
  // runs in through PluginHost::runningPlugin()
  int r = engine->SetDefaultNamespace("log");
  r = r >= 0 ? engine->RegisterGlobalFunction("void info(const string &in message)", asMETHOD(PluginLog, scriptInfo), asCALL_THISCALL_ASGLOBAL, &m_log) : r;
  r = r >= 0 ? engine->RegisterGlobalFunction("void warn(const string &in message)", asMETHOD(PluginLog, scriptWarning), asCALL_THISCALL_ASGLOBAL, &m_log) : r;
  r = r >= 0 ? engine->RegisterGlobalFunction("void error(const string &in message)", asMETHOD(PluginLog, scriptError), asCALL_THISCALL_ASGLOBAL, &m_log) : r;
  r = r >= 0 ? engine->SetDefaultNamespace("") : r;
  r = r >= 0 ? engine->RegisterGlobalFunction("bool pluginAvailable(const string &in identifier)", asMETHOD(EditorPluginManager, pluginLoaded), asCALL_THISCALL_ASGLOBAL, this) : r;
  return r >= 0 && m_extensions->registerBindings(engine);
}

void EditorPluginManager::shutdownAllPlugins() {
#if !ORE_DISABLE_SCRIPTING
  if (!m_host) {
    return;
  }
  unloadAll();
  m_host->setDebugHooks(nullptr);
  m_debugger.reset();
  m_extensions.reset();
  m_host.reset();
#endif
}

void EditorPluginManager::update() {
#if !ORE_DISABLE_SCRIPTING
  if (!m_host) {
    return;
  }
  // Changes in the Settings dialog take effect straight away
  if (const bool developer = developerMode(); developer != m_debugger->enabled()) {
    m_debugger->setEnabled(developer);
  }
  m_host->setTimeLimit(std::chrono::seconds(std::clamp(SettingsManager::instance().getValue<int>(TimeLimitSetting, 5), 0, 600)));
  if (m_reloadRequested.exchange(false)) {
    reload();
  }
#endif
}

void EditorPluginManager::wrote(const std::filesystem::path& file) {
  std::error_code error;
  const auto time = std::filesystem::last_write_time(file, error);
  if (!error) {
    std::scoped_lock lock(m_writtenMutex);
    m_written[file] = time;
  }
}

void EditorPluginManager::onPluginsChanged(const std::filesystem::path& path) {
  // On the folder watcher's thread
  if (path.filename() == ".gitkeep") {
    return;
  }
  std::error_code error;
  const auto time = std::filesystem::last_write_time(path, error);
  {
    std::scoped_lock lock(m_writtenMutex);
    if (const auto it = m_written.find(path); it != m_written.end() && !error && it->second == time) {
      return;
    }
  }
  m_reloadRequested = true;
}

const EditorPluginManager::Plugin* EditorPluginManager::plugin(const std::string& identifier) const {
  const auto it = std::ranges::find_if(m_plugins, [&](const Plugin& p) { return p.info.identifier == identifier && p.manifestError.empty(); });
  return it == m_plugins.end() ? nullptr : &*it;
}

EditorPluginManager::Plugin* EditorPluginManager::find(const std::string& identifier) { return const_cast<Plugin*>(plugin(identifier)); }

bool EditorPluginManager::pluginLoaded(const std::string& identifier) const {
  const Plugin* found = plugin(identifier);
  return found && found->status == PluginStatus::Loaded;
}

bool EditorPluginManager::developerMode() { return SettingsManager::instance().getValue<bool>(DeveloperModeSetting, false); }

void EditorPluginManager::setEnabled(const std::string& identifier, const bool enabled) {
  auto states = pluginStates();
  states[identifier].enabled = enabled;
  SettingsManager::instance().setValue("plugins", states);
  requestReload();
}

void EditorPluginManager::fail(Plugin& plugin, const PluginStatus status, std::string detail) {
  plugin.status = status;
  plugin.detail = std::move(detail);
  const PluginLog::Source source = status == PluginStatus::CompileError ? PluginLog::Source::Compile : status == PluginStatus::LoadError ? PluginLog::Source::Runtime : PluginLog::Source::Resolve;
  m_log.add(PluginLog::Level::Error, source, plugin.info.identifier, std::format("{}: {}", toString(status), plugin.detail));
}

// 1. Read every plugin's meta.json: the editor's own first, so a user's plugin can't stand in for one of them

void EditorPluginManager::discover() {
  m_plugins.clear();
  std::map<std::string, std::filesystem::path> identifiers;
  discoverIn(m_builtInDirectory, true, identifiers);
  discoverIn(m_directory, false, identifiers);
}

void EditorPluginManager::discoverIn(const std::filesystem::path& directory, const bool builtIn, std::map<std::string, std::filesystem::path>& identifiers) {
  std::error_code error;
  std::vector<std::filesystem::path> folders;
  for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
    if (entry.is_directory()) {
      folders.push_back(entry.path());
    }
  }
  std::ranges::sort(folders);

  const auto states = pluginStates();
  for (const auto& folder : folders) {
    const auto metaPath = folder / "meta.json";
    if (!std::filesystem::is_regular_file(metaPath)) {
      continue;
    }
    Plugin plugin;
    plugin.directory = folder;
    plugin.builtIn = builtIn;
    try {
      std::ifstream file(metaPath);
      plugin.info = nlohmann::ordered_json::parse(file).get<PluginInfo>();
      if (const auto [it, added] = identifiers.emplace(plugin.info.identifier, folder); !added) {
        plugin.manifestError = std::format("{} already has the identifier {}", it->second.generic_string(), plugin.info.identifier);
      } else if (!std::filesystem::is_regular_file(plugin.info.mainScriptPath(folder)) && !(plugin.info.compiled && std::filesystem::is_regular_file(plugin.info.bytecodePath(folder)))) {
        plugin.manifestError =
            plugin.info.compiled ? std::format("Neither src/{0}.as nor bin/{0}.plug is there", plugin.info.mainScript) : std::format("Its main script, src/{}.as, isn't there", plugin.info.mainScript);
      }
    } catch (const std::exception& e) { plugin.manifestError = e.what(); }
    if (plugin.info.identifier.empty()) {
      plugin.info.identifier = folder.filename().string();
    }
    if (plugin.info.name.empty()) {
      plugin.info.name = plugin.info.identifier;
    }
    if (!plugin.manifestError.empty()) {
      plugin.status = PluginStatus::InvalidManifest;
      plugin.detail = plugin.manifestError;
      m_log.add(PluginLog::Level::Error, PluginLog::Source::Resolve, plugin.info.identifier, std::format("{}: {}", metaPath.generic_string(), plugin.manifestError));
    }
    // Its files besides meta.json, for the Plugin Manager
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, error)) {
      if (entry.is_regular_file() && entry.path().filename() != "meta.json" && entry.path().filename() != ".gitkeep") {
        plugin.info.files[entry.path()] = std::filesystem::relative(entry.path(), folder);
      }
    }
    plugin.binaryOnly = plugin.manifestError.empty() && !std::filesystem::is_regular_file(plugin.info.mainScriptPath(folder));
    const auto state = states.find(plugin.info.identifier);
    plugin.enabled = builtIn || state == states.end() || state->second.enabled;
    m_plugins.push_back(std::move(plugin));
  }
}

// 3. Linking: what a plugin's dependencies give it, as declarations built in before its own scripts

std::string EditorPluginManager::linkDeclarations(const Plugin& plugin) const {
  // Declarations by namespace, each once: a type a library got from another library is declared by both
  std::map<std::string, std::vector<std::string>> byNamespace;
  std::set<std::string> declared;
  const auto declare = [&](const std::string& nameSpace, const std::string& key, std::string declaration) {
    if (declared.insert(key).second) {
      byNamespace[nameSpace].push_back(std::move(declaration));
    }
  };

  for (const PluginLink& link : plugin.links) {
    const auto it = std::ranges::find_if(m_plugins, [&](const Plugin& p) { return p.info.identifier == link.identifier && p.manifestError.empty(); });
    if (it == m_plugins.end() || !it->module) {
      continue;
    }
    asIScriptModule* module = it->module;
    for (asUINT i = 0; i < module->GetObjectTypeCount(); ++i) {
      asITypeInfo* type = module->GetObjectTypeByIndex(i);
      if (!(type->GetFlags() & asOBJ_SHARED)) {
        continue;
      }
      // Interfaces are script objects that can't be created; abstract classes can't either, but say so
      const bool isInterface = (type->GetFlags() & asOBJ_SCRIPT_OBJECT) && !(type->GetFlags() & asOBJ_ABSTRACT) && type->GetFactoryCount() == 0;
      const std::string kind = isInterface ? "interface" : "class";
      declare(type->GetNamespace(), std::format("{}::{}", type->GetNamespace(), type->GetName()), std::format("external shared {} {};", kind, type->GetName()));
    }
    for (asUINT i = 0; i < module->GetEnumCount(); ++i) {
      asITypeInfo* type = module->GetEnumByIndex(i);
      if (type->GetFlags() & asOBJ_SHARED) {
        declare(type->GetNamespace(), std::format("{}::{}", type->GetNamespace(), type->GetName()), std::format("external shared enum {};", type->GetName()));
      }
    }
    for (asUINT i = 0; i < module->GetFunctionCount(); ++i) {
      asIScriptFunction* function = module->GetFunctionByIndex(i);
      if (function->IsShared()) {
        declare(function->GetNamespace(), function->GetDeclaration(true, true, false), std::format("external shared {};", function->GetDeclaration(true, false, true)));
      }
    }
    for (asIScriptFunction* function : it->exports) {
      if (!function->IsShared()) {
        declare(function->GetNamespace(), function->GetDeclaration(true, true, false), std::format("import {} from \"{}\";", function->GetDeclaration(true, false, true), link.identifier));
      }
    }
  }

  std::string text = std::format("// What {} links against, declared by the plugin manager\n", plugin.info.identifier);
  for (const auto& [nameSpace, declarations] : byNamespace) {
    const std::string indent = nameSpace.empty() ? "" : "  ";
    if (!nameSpace.empty()) {
      text += std::format("namespace {} {{\n", nameSpace);
    }
    for (const std::string& declaration : declarations) {
      text += indent + declaration + "\n";
    }
    if (!nameSpace.empty()) {
      text += "}\n";
    }
  }
  return text;
}

// 3 and 4. Build a plugin and start it

void EditorPluginManager::load(Plugin& plugin) {
  // What it links against may have failed to build after the resolver let it through
  for (auto link = plugin.links.begin(); link != plugin.links.end();) {
    const Plugin* dependency = find(link->identifier);
    if (dependency && dependency->status == PluginStatus::Loaded) {
      ++link;
      continue;
    }
    const std::string why = dependency ? toString(dependency->status) : "missing";
    if (link->optional) {
      plugin.notes.push_back(std::format("Optional dependency left out: {} failed to load ({})", link->identifier, why));
      link = plugin.links.erase(link);
      continue;
    }
    fail(plugin, PluginStatus::Blocked, std::format("Needs {}, which failed to load ({})", link->identifier, why));
    return;
  }

  std::vector<std::pair<std::string, std::string>> words{{"ORE_EDITOR", ""}};
  for (const PluginLink& link : plugin.links) {
    const Plugin* dependency = find(link.identifier);
    words.emplace_back(availabilityWord(link.identifier), "");
    words.emplace_back(versionWord(link.identifier), std::to_string(versionNumber(dependency->info.version)));
  }
  plugin.linkDeclarations = linkDeclarations(plugin);
  if (!buildModule(plugin, words)) {
    return;
  }
  if (plugin.module->BindAllImportedFunctions() < 0) {
    // Name what's missing: only bytecode gets this far without them, as a build would have failed
    std::string missing;
    for (asUINT i = 0; i < plugin.module->GetImportedFunctionCount(); ++i) {
      const char* library = plugin.module->GetImportedFunctionSourceModule(i);
      const asIScriptModule* source = m_host->engine()->GetModule(library, asGM_ONLY_IF_EXISTS);
      const char* declaration = plugin.module->GetImportedFunctionDeclaration(i);
      if (!source || !source->GetFunctionByDecl(declaration)) {
        missing += std::format("{}{} from {}", missing.empty() ? "" : "; ", declaration, library);
      }
    }
    fail(plugin, PluginStatus::LoadError,
         std::format("It imports what the libraries it links no longer have: {}{}", missing.empty() ? "some functions" : missing,
                     plugin.builtAgainst.empty() ? "" : std::format(". It was built against {}", plugin.builtAgainst)));
    return;
  }

  if (plugin.info.type == PluginInfo::Type::Plugin) {
    // The plugin is its class that extends EditorPlugin, the shared class from ore.core
    const Plugin* core = find(CoreLibraryIdentifier);
    asITypeInfo* base = core && core->module ? core->module->GetTypeInfoByName("EditorPlugin") : nullptr;
    std::vector<asITypeInfo*> candidates;
    for (asUINT i = 0; base && i < plugin.module->GetObjectTypeCount(); ++i) {
      asITypeInfo* type = plugin.module->GetObjectTypeByIndex(i);
      if (type != base && type->DerivesFrom(base) && !(type->GetFlags() & asOBJ_ABSTRACT) && !(type->GetFlags() & asOBJ_SHARED)) {
        candidates.push_back(type);
      }
    }
    if (candidates.size() != 1) {
      std::string names;
      for (const asITypeInfo* type : candidates) {
        names += std::string(names.empty() ? "" : ", ") + type->GetName();
      }
      fail(plugin, PluginStatus::LoadError, candidates.empty() ? "It has no class that extends EditorPlugin" : std::format("It has more than one class that extends EditorPlugin: {}", names));
      return;
    }
    plugin.instance = m_host->create(candidates.front());
    if (!plugin.instance) {
      fail(plugin, PluginStatus::LoadError, std::format("Creating {} failed", candidates.front()->GetName()));
      return;
    }
    if (!m_host->call(plugin.instance, "void onLoad()")) {
      m_extensions->removeExtensionsOf(plugin.info.identifier);
      plugin.instance = {};
      fail(plugin, PluginStatus::LoadError, "onLoad failed");
      return;
    }
    if (m_projectOpen) {
      m_host->call(plugin.instance, "void onProjectOpened()");
    }
  }
  plugin.status = PluginStatus::Loaded;
  plugin.detail.clear();
}

namespace {
// A file's content as a hash, FNV-1a: the same on every machine, so a copied plugin isn't rebuilt
std::string contentHash(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return {};
  }
  uint64_t hash = 14695981039346656037ull;
  char buffer[4096];
  while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
    for (std::streamsize i = 0; i < file.gcount(); ++i) {
      hash = (hash ^ static_cast<unsigned char>(buffer[i])) * 1099511628211ull;
    }
  }
  return std::format("{:016x}", hash);
}

// What bytecode was built against, kept beside it: bin/<main-script>.plug.json
nlohmann::ordered_json bytecodeRecord(const std::string& linkDeclarations, const std::vector<std::pair<std::string, std::string>>& words, const std::vector<std::string>& sections,
                                      const std::map<std::string, std::string>& dependencies = {}) {
  nlohmann::ordered_json record;
  record["angelscript"] = ANGELSCRIPT_VERSION_STRING;
  // What it was built against, by version, for the Plugin Manager and for errors loading it
  record["dependencies"] = nlohmann::ordered_json::object();
  for (const auto& [identifier, version] : dependencies) {
    record["dependencies"][identifier] = version;
  }
  record["links"] = linkDeclarations;
  record["words"] = nlohmann::ordered_json::object();
  for (const auto& [word, value] : words) {
    record["words"][word] = value;
  }
  record["sources"] = nlohmann::ordered_json::object();
  for (const std::string& section : sections) {
    record["sources"][section] = contentHash(section);
  }
  return record;
}

// Why bytecode built with @p saved can't stand in for building now, or empty if it can
std::string bytecodeMismatch(const nlohmann::ordered_json& saved, const nlohmann::ordered_json& now, const bool hasSource) {
  if (saved.value("angelscript", nlohmann::ordered_json()) != now["angelscript"]) {
    return std::format("it was built with AngelScript {}", saved.value("angelscript", "?"));
  }
  if (saved.value("links", nlohmann::ordered_json()) != now["links"]) {
    return "what it links against has changed";
  }
  if (saved.value("words", nlohmann::ordered_json::object()) != now["words"]) {
    return "the versions or availability of its dependencies have changed";
  }
  if (hasSource && saved.contains("sources")) {
    for (const auto& [section, hash] : saved["sources"].items()) {
      const std::string current = contentHash(section);
      if (!current.empty() && current != hash.get<std::string>()) {
        return std::format("{} has changed", std::filesystem::path(section).filename().string());
      }
    }
  }
  return {};
}
} // namespace

std::map<std::string, std::string> EditorPluginManager::linkedVersions(const Plugin& plugin) const {
  std::map<std::string, std::string> versions;
  for (const PluginLink& link : plugin.links) {
    if (const auto it = std::ranges::find_if(m_plugins, [&](const Plugin& p) { return p.info.identifier == link.identifier; }); it != m_plugins.end()) {
      versions[link.identifier] = it->info.version.toString();
    }
  }
  return versions;
}

std::filesystem::path EditorPluginManager::exportBinaryOnly(const std::string& identifier, const bool keepDebugInfo, const bool compress) {
  Plugin* found = find(identifier);
  if (!found || !found->module || found->binaryOnly) {
    return {};
  }
  Plugin& plugin = *found;
  const auto folder = m_directory.parent_path() / "exported" / plugin.directory.filename();
  std::error_code error;
  std::filesystem::remove_all(folder, error);
  std::filesystem::create_directories(folder / "bin", error);

  // meta.json as it is, but compiled
  nlohmann::ordered_json meta;
  try {
    std::ifstream file(plugin.directory / "meta.json");
    meta = nlohmann::ordered_json::parse(file);
  } catch (const std::exception& e) {
    m_log.add(PluginLog::Level::Error, PluginLog::Source::Compile, plugin.info.identifier, std::format("Couldn't export: {}", e.what()));
    return {};
  }
  meta["compiled"] = true;

  const auto bytecode = plugin.info.bytecodePath(folder);
  auto recordPath = bytecode;
  recordPath += ".json";
  std::vector<std::pair<std::string, std::string>> words{{"ORE_EDITOR", ""}};
  for (const auto& [identifier, version] : linkedVersions(plugin)) {
    words.emplace_back(availabilityWord(identifier), "");
    words.emplace_back(versionWord(identifier), std::to_string(versionNumber(*Version::parse(version))));
  }
  // No sources: there are none to check against once it ships
  nlohmann::ordered_json record = bytecodeRecord(plugin.linkDeclarations, words, {}, linkedVersions(plugin));
  record["debugInfo"] = keepDebugInfo;
  record["exports"] = nlohmann::ordered_json::array();
  for (const asIScriptFunction* function : plugin.exports) {
    record["exports"].push_back(function->GetDeclaration(true, true, false));
  }
  std::ofstream recordFile(recordPath);
  std::ofstream metaFile(folder / "meta.json");
  if (!m_host->saveBytecode(plugin.module, bytecode, !keepDebugInfo, compress) || !(recordFile << record.dump(2)) || !(metaFile << meta.dump(4))) {
    m_log.add(PluginLog::Level::Error, PluginLog::Source::Compile, plugin.info.identifier, std::format("Couldn't export to {}", folder.generic_string()));
    return {};
  }
  m_log.add(PluginLog::Level::Info, PluginLog::Source::Compile, plugin.info.identifier,
            std::format("Exported a binary-only copy to {} ({} bytes{}{})", folder.generic_string(), std::filesystem::file_size(bytecode, error), compress ? ", compressed" : "",
                        keepDebugInfo ? ", with debug info" : ""));
  return folder;
}

bool EditorPluginManager::buildModule(Plugin& plugin, const std::vector<std::pair<std::string, std::string>>& words) {
  const std::string& identifier = plugin.info.identifier;
  const auto bytecode = plugin.info.bytecodePath(plugin.directory);
  auto recordPath = bytecode;
  recordPath += ".json";
  const bool hasSource = std::filesystem::is_regular_file(plugin.info.mainScriptPath(plugin.directory));
  // Plugin developer mode saves every plugin's bytecode, so any of them can be shipped compiled
  const bool saveBytecode = !plugin.builtIn && (plugin.info.compiled || developerMode());

  // The compiled copy, if the plugin asks for it and it was built against what it links now
  if (plugin.info.compiled && std::filesystem::is_regular_file(bytecode)) {
    std::string why;
    nlohmann::ordered_json saved;
    try {
      std::ifstream file(recordPath);
      saved = nlohmann::ordered_json::parse(file);
      std::vector<std::string> sections;
      const nlohmann::ordered_json sources = saved.value("sources", nlohmann::ordered_json::object());
      for (const auto& [section, time] : sources.items()) {
        sections.push_back(section);
      }
      why = bytecodeMismatch(saved, bytecodeRecord(plugin.linkDeclarations, words, sections), hasSource);
    } catch (const std::exception&) { why = std::format("bin/{} is missing or unreadable", recordPath.filename().string()); }
    // Bytecode only: it can't be rebuilt, so it's loaded as it is, and loading checks what it links
    std::string builtAgainst;
    const nlohmann::ordered_json dependencies = saved.value("dependencies", nlohmann::ordered_json::object());
    for (const auto& [dependency, version] : dependencies.items()) {
      builtAgainst += std::format("{}{} {}", builtAgainst.empty() ? "" : ", ", dependency, version.get<std::string>());
    }
    if (!hasSource && !why.empty() && saved.value("angelscript", nlohmann::ordered_json()) == ANGELSCRIPT_VERSION_STRING) {
      plugin.notes.push_back(std::format("Bytecode only, loaded although {}", why));
      why.clear();
    }
    if (why.empty() && m_host->loadBytecode(identifier, bytecode)) {
      plugin.module = m_host->engine()->GetModule(identifier.c_str());
      plugin.fromBytecode = true;
      plugin.builtAgainst = builtAgainst;
      plugin.bytecodeNote = std::format("Loaded from bin/{}{}", bytecode.filename().string(), builtAgainst.empty() ? "" : std::format(", built against {}", builtAgainst));
      // [export] isn't kept in bytecode; the record lists what was exported
      for (const auto& declaration : saved.value("exports", nlohmann::ordered_json::array())) {
        for (asUINT i = 0; i < plugin.module->GetFunctionCount(); ++i) {
          asIScriptFunction* function = plugin.module->GetFunctionByIndex(i);
          if (declaration.get<std::string>() == function->GetDeclaration(true, true, false)) {
            plugin.exports.push_back(function);
          }
        }
      }
      const nlohmann::ordered_json sources = saved.value("sources", nlohmann::ordered_json::object());
      for (const auto& [section, time] : sources.items()) {
        plugin.sections.push_back(section);
      }
      return true;
    }
    if (why.empty()) {
      why = builtAgainst.empty() ? std::format("bin/{} couldn't be loaded", bytecode.filename().string())
                                 : std::format("bin/{} couldn't be loaded with what's installed; it was built against {}", bytecode.filename().string(), builtAgainst);
    }
    if (!hasSource) {
      fail(plugin, PluginStatus::CompileError, std::format("Its compiled copy can't be used: {}; and it has no source to build from", why));
      return false;
    }
    plugin.bytecodeNote = std::format("Built from source: its compiled copy can't be used, as {}", why);
    m_log.add(PluginLog::Level::Info, PluginLog::Source::Compile, identifier, plugin.bytecodeNote);
  }

  PluginHost::BuildResult build;
  const bool built = m_host->build(identifier, plugin.info.mainScriptPath(plugin.directory), plugin.linkDeclarations, words, build);
  plugin.sections = build.sections;
  if (!built) {
    fail(plugin, PluginStatus::CompileError, "It didn't compile; the errors are in the Plugin Log");
    return false;
  }
  plugin.module = build.module;
  plugin.exports = build.exports;

  if (saveBytecode) {
    nlohmann::ordered_json record = bytecodeRecord(plugin.linkDeclarations, words, build.sections, linkedVersions(plugin));
    record["exports"] = nlohmann::ordered_json::array();
    for (const asIScriptFunction* function : build.exports) {
      record["exports"].push_back(function->GetDeclaration(true, true, false));
    }
    std::ofstream file;
    const bool saved = m_host->saveBytecode(plugin.module, bytecode) && (file.open(recordPath), file << record.dump(2), file.good());
    file.close();
    wrote(bytecode);
    wrote(recordPath);
    if (saved) {
      if (plugin.bytecodeNote.empty()) {
        plugin.bytecodeNote = std::format("Built from source, saved to bin/{}", bytecode.filename().string());
      } else {
        plugin.bytecodeNote += std::format("; saved again to bin/{}", bytecode.filename().string());
      }
    } else {
      m_log.add(PluginLog::Level::Warning, PluginLog::Source::Compile, identifier, std::format("Couldn't save its bytecode to {}", bytecode.generic_string()));
    }
  }
  return true;
}

void EditorPluginManager::reload() {
  if (!m_host) {
    return;
  }
  unloadAll();
  m_log.setBaseDirectory(m_directory.generic_string());
  discover();

  // 2. Resolve
  std::vector<PluginCandidate> candidates;
  for (const Plugin& plugin : m_plugins) {
    if (plugin.manifestError.empty()) {
      candidates.push_back({&plugin.info, plugin.enabled});
    }
  }
  const ResolvedPlugins resolved = resolvePlugins(candidates);
  for (Plugin& plugin : m_plugins) {
    if (!plugin.manifestError.empty()) {
      continue;
    }
    const PluginResolution& resolution = resolved.plugins.at(plugin.info.identifier);
    plugin.status = resolution.status;
    plugin.detail = resolution.detail;
    plugin.links = resolution.links;
    plugin.notes = resolution.notes;
    if (isFailure(plugin.status)) {
      m_log.add(PluginLog::Level::Error, PluginLog::Source::Resolve, plugin.info.identifier, std::format("{}: {}", toString(plugin.status), plugin.detail));
    }
    for (const std::string& note : plugin.notes) {
      m_log.add(PluginLog::Level::Info, PluginLog::Source::Resolve, plugin.info.identifier, note);
    }
  }

  // 3 and 4. Load in order
  m_loadOrder = resolved.loadOrder;
  for (size_t i = 0; i < m_loadOrder.size(); ++i) {
    Plugin* plugin = find(m_loadOrder[i]);
    plugin->loadIndex = static_cast<int>(i);
    load(*plugin);
  }
  int loaded = 0;
  for (const Plugin& plugin : m_plugins) {
    loaded += plugin.status == PluginStatus::Loaded;
  }
  m_log.add(PluginLog::Level::Info, PluginLog::Source::Resolve, "", std::format("Loaded {} of {} plugins", loaded, m_plugins.size()));
  updateDebugSources();
}

void EditorPluginManager::unloadAll() {
  // Plugins first, newest first, so each goes while what it uses is still there
  for (auto it = m_loadOrder.rbegin(); it != m_loadOrder.rend(); ++it) {
    Plugin* plugin = find(*it);
    if (plugin && plugin->instance) {
      m_host->call(plugin->instance, "void onUnload()");
      m_extensions->removeExtensionsOf(plugin->info.identifier);
      plugin->instance = {};
    }
  }
  for (auto it = m_loadOrder.rbegin(); it != m_loadOrder.rend(); ++it) {
    Plugin* plugin = find(*it);
    if (plugin && plugin->module) {
      plugin->module->Discard();
      plugin->module = nullptr;
      plugin->exports.clear();
      plugin->fromBytecode = false;
      plugin->builtAgainst.clear();
      plugin->bytecodeNote.clear();
    }
  }
  m_loadOrder.clear();
  m_host->engine()->GarbageCollect();
  updateDebugSources();
}

void EditorPluginManager::updateDebugSources() {
  std::vector<DebugSource> sources;
  for (const std::string& identifier : m_loadOrder) {
    if (const Plugin* plugin = find(identifier); plugin && plugin->status == PluginStatus::Loaded) {
      for (const std::string& section : plugin->sections) {
        sources.push_back({identifier, section});
      }
    }
  }
  // Plugins that didn't compile too, as their errors are in their files
  for (const Plugin& plugin : m_plugins) {
    if (plugin.status == PluginStatus::CompileError) {
      for (const std::string& section : plugin.sections) {
        sources.push_back({plugin.info.identifier, section});
      }
    }
  }
  if (m_debugger) {
    m_debugger->setSources(std::move(sources));
  }
}

void EditorPluginManager::projectOpened() {
  m_projectOpen = true;
  if (!m_host) {
    return;
  }
  for (const std::string& identifier : m_loadOrder) {
    if (const Plugin* plugin = find(identifier); plugin && plugin->instance) {
      m_host->call(plugin->instance, "void onProjectOpened()");
    }
  }
}

void EditorPluginManager::projectClosed() {
  if (m_host && m_projectOpen) {
    for (auto it = m_loadOrder.rbegin(); it != m_loadOrder.rend(); ++it) {
      if (const Plugin* plugin = find(*it); plugin && plugin->instance) {
        m_host->call(plugin->instance, "void onProjectClosed()");
      }
    }
  }
  m_projectOpen = false;
}

void EditorPluginManager::callDraws() {
#if !ORE_DISABLE_SCRIPTING
  if (!m_host) {
    return;
  }
  for (const std::string& identifier : m_loadOrder) {
    if (const Plugin* plugin = find(identifier); plugin && plugin->instance) {
      m_host->callDrawing(plugin->instance, "void onDraw()");
    }
  }
#endif
}

std::string EditorPluginManager::saveMetadata(const std::string& identifier, const PluginInfo& edited) {
  const Plugin* found = plugin(identifier);
  if (!found || found->builtIn) {
    return std::format("{} can't be edited", identifier);
  }
  const auto metaPath = found->directory / "meta.json";
  try {
    nlohmann::ordered_json meta;
    {
      std::ifstream file(metaPath);
      meta = nlohmann::ordered_json::parse(file);
    }
    // Only what can be edited, so the file keeps the rest, and its order, as its author wrote it
    meta["name"] = edited.name;
    meta["author"] = edited.author;
    meta["email"] = edited.email;
    meta["license"] = edited.license;
    meta["version"] = edited.version.toString();
    meta["description"] = edited.description;
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    meta["last-modified"] = std::format("{:%FT%T}", std::chrono::zoned_time(std::chrono::current_zone(), now).get_local_time());
    std::ofstream file(metaPath, std::ios::trunc);
    if (!(file << meta.dump(4))) {
      return std::format("Couldn't write {}", metaPath.generic_string());
    }
  } catch (const std::exception& e) { return std::format("Couldn't update {}: {}", metaPath.generic_string(), e.what()); }
  requestReload();
  return {};
}
