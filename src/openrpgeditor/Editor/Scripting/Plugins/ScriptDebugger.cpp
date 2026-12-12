#include "Editor/Scripting/Plugins/ScriptDebugger.hpp"

#include "orei18n.hpp"

#include <scriptarray/scriptarray.h>
#include <scriptstdstring/scriptstdstring.h>

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>

namespace {
/**
 * AngelScript, for the source view: the text editor's own definition, with the keywords it's missing from AngelScript
 * 2.39 (and "this", which it lists with a trailing space), and heredoc strings.
 */
const ImGui::TextEditor::Language* angelScriptLanguage() {
  static const ImGui::TextEditor::Language language = [] {
    ImGui::TextEditor::Language l = *ImGui::TextEditor::Language::AngelScript();
    l.keywords.erase("this ");
    for (const char* keyword : {"this", "try", "catch", "foreach", "using", "external", "explicit", "property", "delete"}) {
      l.keywords.insert(keyword);
    }
    l.otherStringStart = "\"\"\"";
    l.otherStringEnd = "\"\"\"";
    return l;
  }();
  return &language;
}

const ImVec4 BreakpointColor{0.9f, 0.3f, 0.28f, 1.f};
const ImVec4 CurrentLineColor{0.95f, 0.8f, 0.3f, 1.f};
const ImVec4 DimColor{0.55f, 0.58f, 0.62f, 1.f};

std::string quotedText(const std::string& text) {
  std::string result = "\"";
  for (const char c : text.substr(0, 200)) {
    if (c == '\n') {
      result += "\\n";
    } else if (c == '"') {
      result += "\\\"";
    } else {
      result += c;
    }
  }
  return result + (text.size() > 200 ? "...\"" : "\"");
}
} // namespace

// Running

void ScriptDebugger::onCallFinished() {
  // Stepping ends with the call that was stepped through
  m_step = Action::Continue;
  m_resumedAt.reset();
}

ScriptDebugger::Position ScriptDebugger::position(asIScriptContext* context) const {
  const char* section = nullptr;
  const int line = context->GetLineNumber(0, nullptr, &section);
  return {section ? section : "", line, context->GetCallstackSize()};
}

void ScriptDebugger::onLine(asIScriptContext* context) {
  // After Stop, AngelScript calls back once more for the aborted context before it unwinds
  if (!m_enabled || isPaused() || context->GetState() != asEXECUTION_ACTIVE) {
    return;
  }
  const Position here = position(context);
  if (m_resumedAt) {
    if (*m_resumedAt == here) {
      return;
    }
    m_resumedAt.reset();
  }

  if (m_pauseRequested) {
    m_pauseRequested = false;
    pause(context, "Paused", false);
    return;
  }
  switch (m_step) {
  case Action::StepInto:
    pause(context, "Stepped", false);
    return;
  case Action::StepOver:
    if (here.depth <= m_stepDepth) {
      pause(context, "Stepped", false);
      return;
    }
    break;
  case Action::StepOut:
    if (here.depth < m_stepDepth) {
      pause(context, "Stepped out", false);
      return;
    }
    break;
  default:
    break;
  }
  if (hasBreakpoint(here.section, here.line)) {
    pause(context, std::format("Breakpoint at {}:{}", displayPath(here.section), here.line), false);
  }
}

void ScriptDebugger::onException(asIScriptContext* context) {
  if (!m_enabled || isPaused() || !breakOnExceptions || context->WillExceptionBeCaught()) {
    return;
  }
  pause(context, std::format("Exception: {}", context->GetExceptionString()), true);
}

void ScriptDebugger::pause(asIScriptContext* context, std::string reason, const bool exception) {
  m_step = Action::Continue;
  if (!m_pauseHandler) {
    return;
  }
  m_context = context;
  m_resumeRequested = false;
  m_reason = std::move(reason);
  m_pausedOnException = exception;
  m_selectedFrame = 0;
  m_action = Action::Continue;
  const Position here = position(context);
  showLocation({here.section, here.line});

  const auto pausedAt = std::chrono::steady_clock::now();
  m_pauseHandler();
  // Time spent paused doesn't count towards the time limit
  m_host.excludeTime(std::chrono::steady_clock::now() - pausedAt);
  m_context = nullptr;
  m_resumeRequested = false;

  if (exception) {
    // The exception unwinds the call whatever was chosen
    return;
  }
  switch (m_action) {
  case Action::Stop:
    m_host.abort(context, "Stopped from the debugger");
    return;
  case Action::StepInto:
  case Action::StepOver:
  case Action::StepOut:
    m_step = m_action;
    m_stepDepth = here.depth;
    break;
  case Action::Continue:
    break;
  }
  m_resumedAt = here;
}

void ScriptDebugger::setEnabled(const bool enabled) {
  m_enabled = enabled;
  if (!enabled) {
    m_pauseRequested = false;
    m_step = Action::Continue;
    m_resumedAt.reset();
  }
}

void ScriptDebugger::resume(const Action action) {
  if (!m_context || m_resumeRequested) {
    return;
  }
  m_action = action;
  // The pause handler watches isPaused(), and returns once this frame is drawn
  m_resumeRequested = true;
}

// Breakpoints and sources

void ScriptDebugger::toggleBreakpoint(const std::string& section, const int line) {
  auto& lines = m_breakpoints[section];
  if (!lines.erase(line)) {
    lines.insert(line);
  }
}

bool ScriptDebugger::hasBreakpoint(const std::string& section, const int line) const {
  const auto it = m_breakpoints.find(section);
  return it != m_breakpoints.end() && it->second.contains(line);
}

void ScriptDebugger::setSources(std::vector<DebugSource> sources) {
  m_sources = std::move(sources);
  // The files may have changed since they were last read
  m_sourceViews.clear();
  if (m_shownSection.empty() && !m_sources.empty()) {
    m_shownSection = m_sources.front().section;
  }
}

void ScriptDebugger::showLocation(const ScriptLocation& location) {
  m_shownSection = location.section;
  m_scrollToLine = location.line;
}

ScriptDebugger::SourceView& ScriptDebugger::sourceView(const std::string& section) {
  auto& view = m_sourceViews[section];
  if (!view) {
    view = std::make_unique<SourceView>();
    ImGui::TextEditor& editor = view->editor;
    editor.SetLanguage(angelScriptLanguage());
    editor.SetReadOnlyEnabled(true);
    editor.SetShowScrollbarMiniMapEnabled(false);
    editor.SetShowWhitespacesEnabled(false);
    std::ifstream file(section, std::ios::binary);
    if (file) {
      std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
      std::erase(text, '\r');
      editor.SetText(text);
      view->loaded = true;
    }
    // The gutter before the line numbers: a breakpoint's dot, and the paused line's arrow. Clicking it sets or clears a
    // breakpoint.
    editor.SetLineDecorator(-3.f, [this, section](ImGui::TextEditor::Decorator& decorator) {
      const int line = decorator.line + 1;
      const ImVec2 start = ImGui::GetCursorScreenPos();
      if (ImGui::InvisibleButton("##gutter", {decorator.width, decorator.height})) {
        toggleBreakpoint(section, line);
      }
      const bool hovered = ImGui::IsItemHovered();
      if (hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      }
      ImDrawList* drawList = ImGui::GetWindowDrawList();
      const float radius = decorator.glyphSize.y * 0.3f;
      const ImVec2 dot{start.x + radius + 2.f, start.y + decorator.height * 0.5f};
      if (hasBreakpoint(section, line)) {
        drawList->AddCircleFilled(dot, radius, ImGui::GetColorU32(BreakpointColor));
      } else if (hovered) {
        drawList->AddCircle(dot, radius, ImGui::GetColorU32(BreakpointColor));
      }
      if (m_context && line == m_sourceViews[section]->markedLine) {
        const float x = start.x + decorator.width - radius * 1.6f - 2.f;
        const float y = start.y + decorator.height * 0.5f;
        drawList->AddTriangleFilled({x, y - radius}, {x + radius * 1.4f, y}, {x, y + radius}, ImGui::GetColorU32(CurrentLineColor));
      }
    });
  }
  return *view;
}

// Drawing

void ScriptDebugger::drawContents() {
  {
    ImGui::HBoxLayout toolbar("##debugger_toolbar", {-1, 0});
    toolbar.addWidget();
    if (ImGui::Button(trNOOP("Pause"))) {
      requestPause();
    }
    ImGui::SetItemTooltip("%s", trNOOP("Break at the next line a plugin runs"));
    toolbar.addWidget();
    if (ImGui::Button(trNOOP("Clear Breakpoints"))) {
      clearBreakpoints();
    }
    toolbar.addWidget();
    drawSettings();
    if (m_pauseRequested) {
      toolbar.addWidget();
      ImGui::TextColored(CurrentLineColor, "%s", trNOOP("Waiting for a plugin to run..."));
    }
  }
  ImGui::HBoxLayout body("##debugger_body", {-1, 0});
  body.addWidget();
  GroupBox files(trNOOP("Files"), "##debugger_files", {ImGui::GetFontSize() * 14, 0});
  if (files.begin()) {
    ImGui::BeginChild("##debugger_files_list", {-1, ImGui::GetTextLineHeightWithSpacing() * 28});
    drawSourceList();
    ImGui::EndChild();
  }
  files.end();
  body.addWidget(1.f);
  GroupBox source(trNOOP("Source"), "##debugger_source", {-1, 0});
  if (source.begin()) {
    ImGui::BeginChild("##debugger_source_view", {-1, ImGui::GetTextLineHeightWithSpacing() * 28});
    drawSource(m_shownSection, 0);
    ImGui::EndChild();
  }
  source.end();
}

void ScriptDebugger::drawSettings() {
  // The time limit is in the Settings dialog, as it applies outside plugin developer mode too
  ImGui::Checkbox(trNOOP("Break on exceptions"), &breakOnExceptions);
}

void ScriptDebugger::drawSourceList() {
  std::string plugin;
  for (const DebugSource& source : m_sources) {
    if (source.plugin != plugin) {
      plugin = source.plugin;
      ImGui::SeparatorText(plugin.c_str());
    }
    const auto breakpoints = m_breakpoints.find(source.section);
    const size_t count = breakpoints == m_breakpoints.end() ? 0 : breakpoints->second.size();
    std::string label = std::filesystem::path(source.section).filename().string();
    if (count > 0) {
      label += std::format(" ({})", count);
    }
    if (ImGui::Selectable(std::format("{}##{}", label, source.section).c_str(), source.section == m_shownSection)) {
      m_shownSection = source.section;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", displayPath(source.section).c_str());
    }
  }
  if (m_sources.empty()) {
    ImGui::TextDisabled("No plugins are loaded");
  }
}

void ScriptDebugger::drawSource(const std::string& section, const int currentLine) {
  if (section.empty()) {
    ImGui::TextDisabled("Choose a file");
    return;
  }
  ImGui::TextDisabled("%s", displayPath(section).c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("- click beside a line number to set a breakpoint");
  ImGui::Separator();
  SourceView& view = sourceView(section);
  if (!view.loaded) {
    ImGui::TextDisabled("Can't read this file");
    return;
  }

  // The paused line, marked in the line numbers and the text
  if (view.markedLine != currentLine) {
    view.editor.ClearMarkers();
    if (currentLine > 0) {
      view.editor.AddMarker(currentLine - 1, ImGui::GetColorU32(CurrentLineColor), ImGui::GetColorU32({0.95f, 0.8f, 0.3f, 0.18f}), "Paused here", "");
    }
    view.markedLine = currentLine;
  }
  if (m_scrollToLine > 0) {
    view.editor.ScrollToLine(m_scrollToLine - 1, ImGui::TextEditor::Scroll::alignMiddle);
    m_scrollToLine = 0;
  }
  view.editor.Render("##source_text");
}

void ScriptDebugger::drawToolbar() {
  const auto button = [&](const char* label, const ImGuiKeyChord key, const Action action, const bool enabled = true) {
    ImGui::BeginDisabled(!enabled);
    if (ImGui::Button(label) || (enabled && ImGui::IsKeyChordPressed(key))) {
      resume(action);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
  };
  // Steps make no sense once an exception is unwinding the call
  button("Continue (F5)", ImGuiKey_F5, Action::Continue);
  button("Step over (F10)", ImGuiKey_F10, Action::StepOver, !m_pausedOnException);
  button("Step into (F11)", ImGuiKey_F11, Action::StepInto, !m_pausedOnException);
  button("Step out (Shift+F11)", ImGuiMod_Shift | ImGuiKey_F11, Action::StepOut, !m_pausedOnException);
  button("Stop", ImGuiMod_Shift | ImGuiKey_F5, Action::Stop, !m_pausedOnException);
  ImGui::TextDisabled("|");
  ImGui::SameLine();
  drawSettings();
}

void ScriptDebugger::drawPaused() {
  if (!m_context) {
    return;
  }
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  ImGui::Begin("Paused", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

  ImGui::TextColored(m_pausedOnException ? BreakpointColor : CurrentLineColor, "%s", m_reason.c_str());
  if (const asIScriptFunction* function = m_context->GetFunction(0)) {
    ImGui::SameLine();
    ImGui::TextDisabled("in %s, plugin %s", function->GetDeclaration(true, true, false), function->GetModuleName() ? function->GetModuleName() : "?");
  }
  drawToolbar();
  ImGui::Separator();

  const float bottomHeight = ImGui::GetContentRegionAvail().y * 0.42f;
  ImGui::BeginChild("##paused_files", {ImGui::GetFontSize() * 12, -bottomHeight}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  drawSourceList();
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginChild("##paused_source", {0, -bottomHeight}, ImGuiChildFlags_Borders);
  const char* section = nullptr;
  const int line = m_context->GetLineNumber(m_selectedFrame, nullptr, &section);
  drawSource(m_shownSection, section && m_shownSection == section ? line : 0);
  ImGui::EndChild();

  ImGui::BeginChild("##callstack", {ImGui::GetContentRegionAvail().x * 0.38f, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  drawCallStack();
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginChild("##variables", {0, 0}, ImGuiChildFlags_Borders);
  drawVariables();
  ImGui::EndChild();
  ImGui::End();
}

void ScriptDebugger::drawCallStack() {
  ImGui::SeparatorText("Call stack");
  for (asUINT level = 0; level < m_context->GetCallstackSize(); ++level) {
    const asIScriptFunction* function = m_context->GetFunction(level);
    if (!function) {
      continue;
    }
    const char* section = nullptr;
    const int line = m_context->GetLineNumber(level, nullptr, &section);
    const std::string label = std::format("{}  {}:{}", function->GetDeclaration(true, true, false), section ? std::filesystem::path(section).filename().string() : "?", line);
    if (ImGui::Selectable(std::format("{}##frame{}", label, level).c_str(), level == m_selectedFrame)) {
      m_selectedFrame = level;
      if (section) {
        showLocation({section, line});
      }
    }
  }
}

void ScriptDebugger::drawVariables() {
  ImGui::SeparatorText("Variables");
  constexpr ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
  if (!ImGui::BeginTable("##vars", 3, flags)) {
    return;
  }
  ImGui::TableSetupScrollFreeze(0, 1);
  ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.f);
  ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.4f);
  ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.8f);
  ImGui::TableHeadersRow();

  int id = 0;
  const asUINT level = m_selectedFrame;
  const auto group = [&](const char* title) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    return ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAllColumns);
  };

  if (void* self = m_context->GetThisPointer(level)) {
    // The object the method was called on, opened as "this"
    drawValue("this", &self, m_context->GetThisTypeId(level) | asTYPEID_OBJHANDLE, id, 0, true);
  }

  if (group("Locals")) {
    const int count = m_context->GetVarCount(level);
    for (int i = 0; i < count; ++i) {
      const char* name = nullptr;
      int typeId = 0;
      m_context->GetVar(i, level, &name, &typeId);
      if (!name || !*name || !m_context->IsVarInScope(i, level)) {
        continue;
      }
      void* address = m_context->GetAddressOfVar(i, level);
      if (!address) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TreeNodeEx(name, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen);
        ImGui::TableNextColumn();
        ImGui::TextDisabled("(not set yet)");
        continue;
      }
      // Objects held by value come back as the object; drawValue takes the address of the handle for those
      if ((typeId & asTYPEID_MASK_OBJECT) && !(typeId & asTYPEID_OBJHANDLE)) {
        void* object = address;
        drawValue(name, &object, typeId | asTYPEID_OBJHANDLE, id, 0, true);
      } else {
        drawValue(name, address, typeId, id);
      }
    }
    ImGui::TreePop();
  }

  const asIScriptFunction* function = m_context->GetFunction(level);
  if (asIScriptModule* module = function ? function->GetModule() : nullptr; module && group(std::format("Globals of {}", module->GetName()).c_str())) {
    for (asUINT i = 0; i < module->GetGlobalVarCount(); ++i) {
      const char* name = nullptr;
      const char* nameSpace = nullptr;
      int typeId = 0;
      module->GetGlobalVar(i, &name, &nameSpace, &typeId);
      const std::string fullName = nameSpace && *nameSpace ? std::format("{}::{}", nameSpace, name) : name;
      void* address = module->GetAddressOfGlobalVar(i);
      if ((typeId & asTYPEID_MASK_OBJECT) && !(typeId & asTYPEID_OBJHANDLE)) {
        drawValue(fullName.c_str(), &address, typeId | asTYPEID_OBJHANDLE, id, 0, true);
      } else {
        drawValue(fullName.c_str(), address, typeId, id);
      }
    }
    ImGui::TreePop();
  }
  ImGui::EndTable();
}

// A value, its type, and its members as children. For handles, @p address points at the handle.
void ScriptDebugger::drawValue(const char* name, void* address, int typeId, int& id, const int depth, const bool byValue) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  ImGui::PushID(++id);

  const bool isHandle = (typeId & asTYPEID_OBJHANDLE) != 0;
  const int baseTypeId = typeId & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
  asITypeInfo* type = m_engine->GetTypeInfoById(baseTypeId);
  const std::string typeName = m_engine->GetTypeDeclaration(byValue ? baseTypeId : typeId, true);

  const auto leaf = [&](const std::string& value) {
    ImGui::TreeNodeEx(name, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAllColumns);
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(value.c_str());
    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", typeName.c_str());
    ImGui::PopID();
  };

  // Numbers and bools
  switch (typeId) {
  case asTYPEID_BOOL:
    return leaf(*static_cast<bool*>(address) ? "true" : "false");
  case asTYPEID_INT8:
    return leaf(std::to_string(*static_cast<int8_t*>(address)));
  case asTYPEID_INT16:
    return leaf(std::to_string(*static_cast<int16_t*>(address)));
  case asTYPEID_INT32:
    return leaf(std::to_string(*static_cast<int32_t*>(address)));
  case asTYPEID_INT64:
    return leaf(std::to_string(*static_cast<int64_t*>(address)));
  case asTYPEID_UINT8:
    return leaf(std::to_string(*static_cast<uint8_t*>(address)));
  case asTYPEID_UINT16:
    return leaf(std::to_string(*static_cast<uint16_t*>(address)));
  case asTYPEID_UINT32:
    return leaf(std::to_string(*static_cast<uint32_t*>(address)));
  case asTYPEID_UINT64:
    return leaf(std::to_string(*static_cast<uint64_t*>(address)));
  case asTYPEID_FLOAT:
    return leaf(std::format("{}", *static_cast<float*>(address)));
  case asTYPEID_DOUBLE:
    return leaf(std::format("{}", *static_cast<double*>(address)));
  default:
    break;
  }
  if (!type) {
    return leaf("?");
  }
  if (type->GetFlags() & asOBJ_ENUM) {
    const int value = *static_cast<int*>(address);
    for (asUINT i = 0; i < type->GetEnumValueCount(); ++i) {
      asINT64 enumValue = 0;
      const char* enumName = type->GetEnumValueByIndex(i, &enumValue);
      if (enumValue == value) {
        return leaf(std::format("{} ({})", enumName, value));
      }
    }
    return leaf(std::to_string(value));
  }

  void* object = isHandle ? *static_cast<void**>(address) : address;
  if (!object) {
    return leaf("null");
  }
  if (type->GetFlags() & asOBJ_FUNCDEF) {
    return leaf(static_cast<asIScriptFunction*>(object)->GetDeclaration(true, true, true));
  }
  if (std::string_view(type->GetName()) == "string") {
    return leaf(quotedText(*static_cast<std::string*>(object)));
  }
  if (depth > 12) {
    return leaf("...");
  }

  const bool isArray = std::string_view(type->GetName()) == "array";
  auto* scriptObject = (baseTypeId & asTYPEID_SCRIPTOBJECT) ? static_cast<asIScriptObject*>(object) : nullptr;
  std::string summary;
  if (isArray) {
    summary = std::format("[{}]", static_cast<CScriptArray*>(object)->GetSize());
  } else if (scriptObject) {
    // A class's own name, which may be a subclass of the handle's type
    summary = std::format("{{{}}}", scriptObject->GetObjectType()->GetName());
  } else {
    summary = std::format("{{{}}}", type->GetName());
  }

  const bool open = ImGui::TreeNodeEx(name, ImGuiTreeNodeFlags_SpanAllColumns);
  ImGui::TableNextColumn();
  ImGui::TextUnformatted(summary.c_str());
  ImGui::TableNextColumn();
  ImGui::TextDisabled("%s", typeName.c_str());
  if (open) {
    if (isArray) {
      auto* array = static_cast<CScriptArray*>(object);
      const int elementTypeId = array->GetElementTypeId();
      const asUINT shown = std::min<asUINT>(array->GetSize(), 500);
      for (asUINT i = 0; i < shown; ++i) {
        void* element = array->At(i);
        const std::string elementName = std::format("[{}]", i);
        if ((elementTypeId & asTYPEID_MASK_OBJECT) && !(elementTypeId & asTYPEID_OBJHANDLE)) {
          drawValue(elementName.c_str(), &element, elementTypeId | asTYPEID_OBJHANDLE, id, depth + 1, true);
        } else {
          drawValue(elementName.c_str(), element, elementTypeId, id, depth + 1);
        }
      }
      if (array->GetSize() > shown) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%u more", array->GetSize() - shown);
      }
    } else if (scriptObject) {
      for (asUINT i = 0; i < scriptObject->GetPropertyCount(); ++i) {
        const int memberTypeId = scriptObject->GetPropertyTypeId(i);
        void* member = scriptObject->GetAddressOfProperty(i);
        if ((memberTypeId & asTYPEID_MASK_OBJECT) && !(memberTypeId & asTYPEID_OBJHANDLE)) {
          drawValue(scriptObject->GetPropertyName(i), &member, memberTypeId | asTYPEID_OBJHANDLE, id, depth + 1, true);
        } else {
          drawValue(scriptObject->GetPropertyName(i), member, memberTypeId, id, depth + 1);
        }
      }
    } else {
      // A type the editor registered: its properties, read at their offsets
      for (asUINT i = 0; i < type->GetPropertyCount(); ++i) {
        const char* memberName = nullptr;
        int memberTypeId = 0;
        int offset = 0;
        bool isReference = false;
        type->GetProperty(i, &memberName, &memberTypeId, nullptr, nullptr, &offset, &isReference);
        void* member = static_cast<char*>(object) + offset;
        if (isReference) {
          member = *static_cast<void**>(member);
        }
        if ((memberTypeId & asTYPEID_MASK_OBJECT) && !(memberTypeId & asTYPEID_OBJHANDLE)) {
          drawValue(memberName, &member, memberTypeId | asTYPEID_OBJHANDLE, id, depth + 1, true);
        } else {
          drawValue(memberName, member, memberTypeId, id, depth + 1);
        }
      }
      if (type->GetPropertyCount() == 0) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("(no fields to show)");
      }
    }
    ImGui::TreePop();
  }
  ImGui::PopID();
}
