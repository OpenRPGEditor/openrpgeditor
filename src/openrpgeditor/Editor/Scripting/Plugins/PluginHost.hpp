#pragma once

#include "Editor/Scripting/Plugins/PluginLog.hpp"
#include "Editor/Scripting/ScriptObject.hpp"

#include <angelscript.h>

#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

/**
 * What a script debugger is told while scripts run. The host calls these from AngelScript's callbacks.
 */
class IScriptDebugHooks {
public:
  virtual ~IScriptDebugHooks() = default;
  // Before each line a script runs
  virtual void onLine(asIScriptContext* context) = 0;
  // When a script throws, before the call stack unwinds
  virtual void onException(asIScriptContext* context) = 0;
  // When the editor's call into a plugin has finished, with what the plugin called back into scripts
  virtual void onCallFinished() = 0;
};

/**
 * Building and running plugins on the editor's script engine.
 *
 * Each plugin is built into a module of its own, named by its identifier. Everything a plugin runs goes through
 * here, so what goes wrong is logged against the plugin it happened in: compiler messages, exceptions with their call
 * stack, and calls stopped for running too long or from the debugger.
 *
 * The engine keeps AngelScript's default of not allowing unsafe references: scripts can't take references to values
 * that might not outlive the call, so the editor's API passes values in and returns them instead.
 */
class PluginHost {
public:
  PluginHost(asIScriptEngine* engine, PluginLog& log);
  ~PluginHost();
  PluginHost(const PluginHost&) = delete;
  PluginHost& operator=(const PluginHost&) = delete;

  [[nodiscard]] asIScriptEngine* engine() const { return m_engine; }
  [[nodiscard]] PluginLog& log() const { return m_log; }

  struct BuildResult {
    asIScriptModule* module{nullptr};
    // The script files that went into it: the main script and what it includes
    std::vector<std::string> sections;
    // Functions marked [export], for plugins that link against this one
    std::vector<asIScriptFunction*> exports;
  };

  /**
   * Builds a plugin into a module named by its identifier: @p linkDeclarations first, declaring what it links
   * against, then its main script and the files it includes. @p words are defined for the preprocessor, a word and
   * its value, or a word and an empty string. Compiler messages go to the log against the plugin.
   */
  bool build(const std::string& plugin, const std::filesystem::path& mainScript, const std::string& linkDeclarations, const std::vector<std::pair<std::string, std::string>>& words,
             BuildResult& result);

  /**
   * Loads bytecode saved with saveBytecode() as the plugin's module. What it links against must be loaded first,
   * and its imported functions are bound by the caller, as for a built module.
   */
  bool loadBytecode(const std::string& plugin, const std::filesystem::path& file);
  /**
   * Saves a module's bytecode with ByteCodeWriter. Debug information is kept, so the debugger can still show where a
   * plugin loaded from bytecode is; @p stripDebugInfo leaves it out, as a plugin shipped only compiled may want.
   * @p compress compresses it with zlib; ByteCodeReader loads either.
   */
  bool saveBytecode(asIScriptModule* module, const std::filesystem::path& file, bool stripDebugInfo = false, bool compress = false);

  // Creates a script object with its default constructor, or nothing if it threw
  ScriptObject create(asITypeInfo* type);

  // Calls a method of a script object by its declaration. Exceptions, and calls that were stopped, are logged.
  bool call(const ScriptObject& object, const char* declaration);
  bool call(const ScriptObject& object, const char* declaration, void* objectArgument);
  /**
   * Calls a method that draws with ImGui. If the script throws or is stopped partway through, what it began and
   * didn't end (group boxes, child windows, IDs) is closed again, so the editor's frame carries on.
   */
  bool callDrawing(const ScriptObject& object, const char* declaration, void* objectArgument = nullptr);
  /**
   * Calls a function handle a script gave the editor, such as a toolbar action's: a function or a delegate of a method.
   * callFunction() calls a void(), callCondition() a bool(), returning @p fallback if it failed.
   */
  bool callFunction(asIScriptFunction* function);
  bool callCondition(asIScriptFunction* function, bool fallback);
  // Calls a method that returns a bool, returning @p fallback if it failed
  bool callBool(const ScriptObject& object, const char* declaration, bool fallback);
  std::string callString(const ScriptObject& object, const char* declaration);
  std::string callString(const ScriptObject& object, const char* declaration, void* objectArgument);

  /**
   * A call running longer than this is stopped, so a plugin stuck in a loop doesn't hang the editor. Zero means no
   * limit. The time counts from when the editor called into a plugin, not from each call the plugin makes back.
   */
  void setTimeLimit(const std::chrono::seconds limit) { m_timeLimit = limit; }
  [[nodiscard]] std::chrono::seconds timeLimit() const { return m_timeLimit; }

  /**
   * Called when a drawing call fails, before ImGui's state is recovered, for what the editor's widgets began for the
   * script and must end themselves, like a GroupBox's draw list channels. Asserts and the error tooltip are off.
   */
  void setDrawingRecovery(std::function<void()> recovery) { m_drawingRecovery = std::move(recovery); }
  // Called after every drawing call, whether it failed or not, with which
  void setAfterDrawing(std::function<void(bool)> afterDrawing) { m_afterDrawing = std::move(afterDrawing); }

  // The debugger, or none
  void setDebugHooks(IScriptDebugHooks* hooks) { m_hooks = hooks; }
  /**
   * Stops the running call, logging @p reason with where it was. For the debugger's Stop.
   */
  void abort(asIScriptContext* context, std::string reason);
  /**
   * Leaves time out of the running call's time limit, as the debugger does for the time a script was paused.
   */
  void excludeTime(const std::chrono::steady_clock::duration duration) { m_callStart += duration; }

  // The plugin whose code is running: the module of the innermost script function, empty if none is
  [[nodiscard]] static std::string runningPlugin();
  // Where the running script is, for what it logs
  [[nodiscard]] static ScriptLocation runningLocation();
  // A context's call stack, innermost first
  [[nodiscard]] static std::vector<ScriptStackFrame> callStack(asIScriptContext* context);

private:
  asIScriptContext* acquireContext();
  void releaseContext(asIScriptContext* context);
  bool prepareMethod(asIScriptContext* context, const ScriptObject& object, const char* declaration);
  bool execute(asIScriptContext* context);
  // Sends the compiler's messages to the log, until the returned guard goes
  class CompilerMessages;

  static void messageCallback(const asSMessageInfo* message, void* param);
  static void lineCallback(asIScriptContext* context, void* param);
  static void exceptionCallback(asIScriptContext* context, void* param);

  asIScriptEngine* m_engine;
  PluginLog& m_log;
  IScriptDebugHooks* m_hooks{nullptr};
  std::function<void()> m_drawingRecovery;
  std::function<void(bool)> m_afterDrawing;
  std::vector<asIScriptContext*> m_freeContexts;
  std::vector<asIScriptContext*> m_contexts;

  // The plugin being built, for its compiler messages, and the last "Compiling ..." the compiler said, which says
  // where the errors after it are
  std::string m_buildingPlugin;
  std::string m_compilingWhat;
  // The call stack where the last exception was thrown, taken before it unwinds
  std::vector<ScriptStackFrame> m_exceptionStack;

  std::chrono::seconds m_timeLimit{5};
  std::chrono::steady_clock::time_point m_callStart;
  int m_callDepth{0};
  // Why the running call was stopped, and where
  std::string m_abortReason;
  std::vector<ScriptStackFrame> m_abortStack;
  std::string m_abortPlugin;
};
