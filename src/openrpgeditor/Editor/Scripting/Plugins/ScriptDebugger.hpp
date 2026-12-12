#pragma once

#include "Editor/Scripting/Plugins/PluginHost.hpp"
#include "Editor/Scripting/Plugins/PluginLog.hpp"

#include <angelscript.h>
#include <TextEditor.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

/**
 * A script file the debugger can show, and the plugin it belongs to.
 */
struct DebugSource {
  std::string plugin;
  // The script section, the file's path as it was built
  std::string section;
};

/**
 * The script debugger: breakpoints, pausing, stepping, breaking on exceptions, and showing where a paused script is,
 * its call stack and its variables.
 *
 * Scripts run on the editor's thread, in the middle of its frame: a tab's draw() is called while the database editor
 * is being drawn. So pausing can't return to the editor's loop. Instead the debugger calls the pause handler, which
 * runs frames of its own, with only the debugger in them, until resume() is called; then the script carries on from
 * where it stopped and the editor's frame with it. The handler gives those frames an ImGui context of their own, as
 * the editor's is halfway through a frame.
 *
 * Time spent paused doesn't count towards the host's time limit. Stop aborts the call through the host, which logs it.
 */
class ScriptDebugger final : public IScriptDebugHooks {
public:
  enum class Action { Continue, StepInto, StepOver, StepOut, Stop };

  ScriptDebugger(PluginHost& host, PluginLog& log)
  : m_host(host)
  , m_log(log)
  , m_engine(host.engine()) {}

  /**
   * Runs frames with only the paused view in them, until the debugger is resumed. See Application::runPausedFrames().
   */
  void setPauseHandler(std::function<void()> handler) { m_pauseHandler = std::move(handler); }

  void onLine(asIScriptContext* context) override;
  void onException(asIScriptContext* context) override;
  void onCallFinished() override;

  /**
   * Off, as it is unless plugin developer mode is on, nothing pauses: no breakpoints, pausing or breaking on
   * exceptions.
   */
  void setEnabled(bool enabled);
  [[nodiscard]] bool enabled() const { return m_enabled; }

  [[nodiscard]] bool isPaused() const { return m_context != nullptr && !m_resumeRequested; }
  void resume(Action action);
  // Breaks at the next line any script runs
  void requestPause() { m_pauseRequested = true; }

  void toggleBreakpoint(const std::string& section, int line);
  [[nodiscard]] bool hasBreakpoint(const std::string& section, int line) const;
  void clearBreakpoints() { m_breakpoints.clear(); }

  bool breakOnExceptions{true};

  void setSources(std::vector<DebugSource> sources);
  // Shows a file in the source view, scrolled to the line
  void showLocation(const ScriptLocation& location);

  /**
   * The Debugger dialog's contents, in the editor while nothing is paused: the plugins' files with their breakpoints,
   * and the settings.
   */
  void drawContents();
  /**
   * The paused view, for the pause handler's frames: what to do next, the source at the paused line, the call stack,
   * and the variables of the selected frame.
   */
  void drawPaused();

private:
  struct Position {
    std::string section;
    int line{0};
    asUINT depth{0};
    bool operator==(const Position&) const = default;
  };

  void pause(asIScriptContext* context, std::string reason, bool exception);
  [[nodiscard]] Position position(asIScriptContext* context) const;
  // The source view of a file: Open RPG Editor's text editor, read-only, with AngelScript highlighting
  struct SourceView {
    ImGui::TextEditor editor;
    bool loaded{false};
    int markedLine{0};
  };
  SourceView& sourceView(const std::string& section);

  void drawToolbar();
  void drawSettings();
  void drawSourceList();
  void drawSource(const std::string& section, int currentLine);
  void drawCallStack();
  void drawVariables();
  // A value and its members. For objects, @p address points at a pointer to the object; @p byValue says the object
  // is held by value rather than by a handle, for the type shown.
  void drawValue(const char* name, void* address, int typeId, int& id, int depth = 0, bool byValue = false);
  [[nodiscard]] std::string displayPath(const std::string& section) const { return m_log.displayPath(section); }

  PluginHost& m_host;
  PluginLog& m_log;
  asIScriptEngine* m_engine;
  bool m_enabled{false};
  std::function<void()> m_pauseHandler;

  // Paused state
  asIScriptContext* m_context{nullptr};
  // Set by resume(): the paused frame finishes drawing, then the script carries on
  bool m_resumeRequested{false};
  std::string m_reason;
  bool m_pausedOnException{false};
  asUINT m_selectedFrame{0};
  Action m_action{Action::Continue};

  // What happens at the next lines
  bool m_pauseRequested{false};
  Action m_step{Action::Continue};
  asUINT m_stepDepth{0};
  // Where the script was resumed: a breakpoint or step doesn't stop it again until it leaves this line
  std::optional<Position> m_resumedAt;

  std::map<std::string, std::set<int>> m_breakpoints;
  std::vector<DebugSource> m_sources;
  std::map<std::string, std::unique_ptr<SourceView>> m_sourceViews;
  std::string m_shownSection;
  int m_scrollToLine{0};
};
