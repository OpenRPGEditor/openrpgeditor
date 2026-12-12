#include "Editor/Scripting/Plugins/PluginHost.hpp"

#include "Editor/Scripting/ByteCodeStream.hpp"

#include <scriptbuilder/scriptbuilder.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <format>

PluginHost::PluginHost(asIScriptEngine* engine, PluginLog& log)
: m_engine(engine)
, m_log(log) {}

PluginHost::~PluginHost() {
  for (asIScriptContext* context : m_contexts) {
    context->Release();
  }
}

// Building

void PluginHost::messageCallback(const asSMessageInfo* message, void* param) {
  auto* host = static_cast<PluginHost*>(param);
  if (message->type == asMSGTYPE_INFORMATION) {
    // "Compiling void MyTab::draw()" comes before the errors in that function; it's kept to say where they are
    host->m_compilingWhat = message->message;
    return;
  }
  std::string text = message->message;
  if (!host->m_compilingWhat.empty()) {
    text += std::format(" ({})", host->m_compilingWhat);
  }
  const PluginLog::Level level = message->type == asMSGTYPE_ERROR ? PluginLog::Level::Error : PluginLog::Level::Warning;
  host->m_log.add(level, PluginLog::Source::Compile, host->m_buildingPlugin, std::move(text), {message->section ? message->section : "", message->row, message->col});
}

/**
 * The engine's message callback is the editor's; while a plugin is built or loaded, the compiler's messages go to the
 * Plugin Log against the plugin instead.
 */
class PluginHost::CompilerMessages {
public:
  CompilerMessages(PluginHost& host, const std::string& plugin)
  : m_host(host) {
    m_host.m_engine->GetMessageCallback(&m_callback, &m_object, &m_convention);
    m_host.m_engine->SetMessageCallback(asFUNCTION(messageCallback), &m_host, asCALL_CDECL);
    m_host.m_buildingPlugin = plugin;
    m_host.m_compilingWhat.clear();
  }
  ~CompilerMessages() {
    m_host.m_buildingPlugin.clear();
    m_host.m_compilingWhat.clear();
    if (m_callback.ptr.f.func) {
      m_host.m_engine->SetMessageCallback(m_callback, m_object, m_convention);
    } else {
      m_host.m_engine->ClearMessageCallback();
    }
  }
  CompilerMessages(const CompilerMessages&) = delete;
  CompilerMessages& operator=(const CompilerMessages&) = delete;

private:
  PluginHost& m_host;
  asSFuncPtr m_callback{0};
  void* m_object{nullptr};
  asDWORD m_convention{0};
};

bool PluginHost::build(const std::string& plugin, const std::filesystem::path& mainScript, const std::string& linkDeclarations, const std::vector<std::pair<std::string, std::string>>& words,
                       BuildResult& result) {
  result = {};
  int r = 0;
  CScriptBuilder builder;
  {
    const CompilerMessages messages(*this, plugin);

    r = builder.StartNewModule(m_engine, plugin.c_str());
    for (const auto& [word, value] : words) {
      builder.DefineWord(word.c_str(), value.c_str());
    }
    if (r >= 0 && !linkDeclarations.empty()) {
      r = builder.AddSectionFromMemory(std::format("[links of {}]", plugin).c_str(), linkDeclarations.c_str());
    }
    if (r >= 0) {
      // The section is named by the file's full path, so the debugger and the log can open it
      r = builder.AddSectionFromFile(mainScript.generic_string().c_str());
    }
    if (r >= 0) {
      r = builder.BuildModule();
    }
  }

  asIScriptModule* module = m_engine->GetModule(plugin.c_str());
  for (unsigned i = 0; i < builder.GetSectionCount(); ++i) {
    const std::string section = builder.GetSectionName(i);
    if (!section.starts_with('[')) {
      result.sections.push_back(section);
    }
  }
  if (r < 0 || !module) {
    if (module) {
      module->Discard();
    }
    return false;
  }

  result.module = module;
  for (asUINT i = 0; i < module->GetFunctionCount(); ++i) {
    asIScriptFunction* function = module->GetFunctionByIndex(i);
    const auto metadata = builder.GetMetadataForFunc(function);
    if (std::ranges::find(metadata, "export") != metadata.end()) {
      result.exports.push_back(function);
    }
  }
  return true;
}

// Bytecode, through the editor's ByteCodeReader and ByteCodeWriter

bool PluginHost::loadBytecode(const std::string& plugin, const std::filesystem::path& file) {
  ByteCodeReader reader(file.generic_string());
  const CompilerMessages messages(*this, plugin);
  asIScriptModule* module = m_engine->GetModule(plugin.c_str(), asGM_ALWAYS_CREATE);
  const int r = module->LoadByteCode(&reader);
  if (r < 0) {
    module->Discard();
    return false;
  }
  return true;
}

bool PluginHost::saveBytecode(asIScriptModule* module, const std::filesystem::path& file, const bool stripDebugInfo, const bool compress) {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  int r = 0;
  {
    // The writer writes the file when it goes
    ByteCodeWriter writer(file.generic_string(), compress);
    r = module->SaveByteCode(&writer, stripDebugInfo);
  }
  return r >= 0 && std::filesystem::is_regular_file(file);
}

// Running

asIScriptContext* PluginHost::acquireContext() {
  // A script can call the editor, which can call a script again, so each call takes a context of its own
  if (!m_freeContexts.empty()) {
    asIScriptContext* context = m_freeContexts.back();
    m_freeContexts.pop_back();
    return context;
  }
  asIScriptContext* context = m_engine->CreateContext();
  m_contexts.push_back(context);
  context->SetLineCallback(asFUNCTION(lineCallback), this, asCALL_CDECL);
  context->SetExceptionCallback(asFUNCTION(exceptionCallback), this, asCALL_CDECL);
  return context;
}

void PluginHost::releaseContext(asIScriptContext* context) {
  context->Unprepare();
  m_freeContexts.push_back(context);
}

void PluginHost::lineCallback(asIScriptContext* context, void* param) {
  auto* host = static_cast<PluginHost*>(param);
  if (host->m_hooks) {
    host->m_hooks->onLine(context);
  }
  if (host->m_timeLimit.count() > 0 && context->GetState() == asEXECUTION_ACTIVE && std::chrono::steady_clock::now() - host->m_callStart > host->m_timeLimit) {
    host->abort(context, std::format("Stopped after running for more than {} seconds", host->m_timeLimit.count()));
  }
}

void PluginHost::exceptionCallback(asIScriptContext* context, void* param) {
  auto* host = static_cast<PluginHost*>(param);
  // The stack unwinds once this returns, so it's taken now for the log
  host->m_exceptionStack = callStack(context);
  if (host->m_hooks) {
    host->m_hooks->onException(context);
  }
}

void PluginHost::abort(asIScriptContext* context, std::string reason) {
  if (m_abortReason.empty()) {
    m_abortReason = std::move(reason);
    m_abortStack = callStack(context);
    const asIScriptFunction* function = context->GetFunction(0);
    m_abortPlugin = function && function->GetModuleName() ? function->GetModuleName() : "";
  }
  context->Abort();
}

bool PluginHost::execute(asIScriptContext* context) {
  // The time limit counts from the editor's call into a plugin; what that plugin calls back into scripts is part of it
  if (m_callDepth++ == 0) {
    m_callStart = std::chrono::steady_clock::now();
  }
  const int result = context->Execute();
  if (--m_callDepth == 0 && m_hooks) {
    m_hooks->onCallFinished();
  }

  if (result == asEXECUTION_EXCEPTION) {
    const asIScriptFunction* function = context->GetExceptionFunction();
    const char* section = nullptr;
    int column = 0;
    const int line = context->GetExceptionLineNumber(&column, &section);
    m_log.add(PluginLog::Entry{
        .level = PluginLog::Level::Error,
        .source = PluginLog::Source::Runtime,
        .plugin = function && function->GetModuleName() ? function->GetModuleName() : "",
        .message = std::format("{} in {}", context->GetExceptionString(), function ? function->GetDeclaration(true, true, false) : "?"),
        .location = {section ? section : "", line, column},
        .callStack = std::move(m_exceptionStack),
    });
    m_exceptionStack.clear();
  } else if (result == asEXECUTION_ABORTED && !m_abortReason.empty()) {
    // Logged once, by the call it was stopped in; the calls into scripts around it return aborted too
    std::vector<ScriptStackFrame> stack = std::move(m_abortStack);
    m_log.add(PluginLog::Entry{
        .level = PluginLog::Level::Error,
        .source = PluginLog::Source::Runtime,
        .plugin = std::move(m_abortPlugin),
        .message = std::move(m_abortReason),
        .location = stack.empty() ? ScriptLocation{} : stack.front().location,
        .callStack = std::move(stack),
    });
    m_abortReason.clear();
    m_abortStack.clear();
    m_abortPlugin.clear();
  }
  return result == asEXECUTION_FINISHED;
}

ScriptObject PluginHost::create(asITypeInfo* type) {
  // The engine makes a factory for the default constructor: "Type @Type()"
  asIScriptFunction* factory = type->GetFactoryByDecl(std::format("{} @{}()", type->GetName(), type->GetName()).c_str());
  if (!factory) {
    m_log.add(PluginLog::Level::Error, PluginLog::Source::Runtime, type->GetModule() ? type->GetModule()->GetName() : "",
              std::format("{} has no constructor that takes no arguments", type->GetName()));
    return {};
  }
  asIScriptContext* context = acquireContext();
  ScriptObject object;
  if (context->Prepare(factory) >= 0 && execute(context)) {
    auto* created = *static_cast<asIScriptObject**>(context->GetAddressOfReturnValue());
    if (created) {
      created->AddRef();
      object = ScriptObject::adopt(created);
    }
  }
  releaseContext(context);
  return object;
}

bool PluginHost::prepareMethod(asIScriptContext* context, const ScriptObject& object, const char* declaration) {
  if (!object) {
    return false;
  }
  asIScriptFunction* method = object.get()->GetObjectType()->GetMethodByDecl(declaration);
  if (!method || context->Prepare(method) < 0) {
    return false;
  }
  context->SetObject(object.get());
  return true;
}

bool PluginHost::call(const ScriptObject& object, const char* declaration) {
  asIScriptContext* context = acquireContext();
  const bool ok = prepareMethod(context, object, declaration) && execute(context);
  releaseContext(context);
  return ok;
}

bool PluginHost::call(const ScriptObject& object, const char* declaration, void* objectArgument) {
  asIScriptContext* context = acquireContext();
  const bool ok = prepareMethod(context, object, declaration) && context->SetArgObject(0, objectArgument) >= 0 && execute(context);
  releaseContext(context);
  return ok;
}

bool PluginHost::callDrawing(const ScriptObject& object, const char* declaration, void* objectArgument) {
  ImGuiErrorRecoveryState state;
  ImGui::ErrorRecoveryStoreState(&state);
  const bool ok = objectArgument ? call(object, declaration, objectArgument) : call(object, declaration);
  if (!ok) {
    // The failure is already in the Plugin Log; recovering quietly, without ImGui's asserts and tooltip
    ImGuiIO& io = ImGui::GetIO();
    const bool assertOnError = io.ConfigErrorRecoveryEnableAssert;
    const bool tooltipOnError = io.ConfigErrorRecoveryEnableTooltip;
    io.ConfigErrorRecoveryEnableAssert = false;
    io.ConfigErrorRecoveryEnableTooltip = false;
    if (m_drawingRecovery) {
      m_drawingRecovery();
    }
    ImGui::ErrorRecoveryTryToRecoverState(&state);
    io.ConfigErrorRecoveryEnableAssert = assertOnError;
    io.ConfigErrorRecoveryEnableTooltip = tooltipOnError;
  }
  if (m_afterDrawing) {
    m_afterDrawing(ok);
  }
  return ok;
}

bool PluginHost::callBool(const ScriptObject& object, const char* declaration, const bool fallback) {
  asIScriptContext* context = acquireContext();
  bool value = fallback;
  if (prepareMethod(context, object, declaration) && execute(context)) {
    value = context->GetReturnByte() != 0;
  }
  releaseContext(context);
  return value;
}

std::string PluginHost::callString(const ScriptObject& object, const char* declaration) {
  asIScriptContext* context = acquireContext();
  std::string value;
  if (prepareMethod(context, object, declaration) && execute(context)) {
    value = *static_cast<std::string*>(context->GetAddressOfReturnValue());
  }
  releaseContext(context);
  return value;
}

std::string PluginHost::callString(const ScriptObject& object, const char* declaration, void* objectArgument) {
  asIScriptContext* context = acquireContext();
  std::string value;
  if (prepareMethod(context, object, declaration) && context->SetArgObject(0, objectArgument) >= 0 && execute(context)) {
    value = *static_cast<std::string*>(context->GetAddressOfReturnValue());
  }
  releaseContext(context);
  return value;
}

bool PluginHost::callFunction(asIScriptFunction* function) {
  if (!function) {
    return false;
  }
  asIScriptContext* context = acquireContext();
  const bool ok = context->Prepare(function) >= 0 && execute(context);
  releaseContext(context);
  return ok;
}

bool PluginHost::callCondition(asIScriptFunction* function, const bool fallback) {
  if (!function) {
    return fallback;
  }
  asIScriptContext* context = acquireContext();
  bool value = fallback;
  if (context->Prepare(function) >= 0 && execute(context)) {
    value = context->GetReturnByte() != 0;
  }
  releaseContext(context);
  return value;
}

std::string PluginHost::runningPlugin() {
  asIScriptContext* context = asGetActiveContext();
  const asIScriptFunction* function = context ? context->GetFunction(0) : nullptr;
  return function && function->GetModuleName() ? function->GetModuleName() : "";
}

ScriptLocation PluginHost::runningLocation() {
  asIScriptContext* context = asGetActiveContext();
  if (!context) {
    return {};
  }
  const char* section = nullptr;
  int column = 0;
  const int line = context->GetLineNumber(0, &column, &section);
  return {section ? section : "", line, column};
}

std::vector<ScriptStackFrame> PluginHost::callStack(asIScriptContext* context) {
  std::vector<ScriptStackFrame> frames;
  for (asUINT level = 0; level < context->GetCallstackSize(); ++level) {
    const asIScriptFunction* function = context->GetFunction(level);
    if (!function) {
      continue;
    }
    const char* section = nullptr;
    int column = 0;
    const int line = context->GetLineNumber(level, &column, &section);
    frames.push_back({function->GetDeclaration(true, true, false), {section ? section : "", line, column}});
  }
  return frames;
}
