#include "Editor/Widgets/TextEditor.hpp"

#include "Database/Database.hpp"
#include "Database/GameConstants.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <TextEditor.h>

#include "Editor/App/Managers/SettingsManager.hpp"
#include <cctype>
#include <chrono>
#include <map>
#include <optional>

namespace {

struct PickerContext {
  ScriptTextEditor* editor = nullptr;
  std::optional<VariableSwitchPicker> picker;
  VariableSwitchPicker::Type type{VariableSwitchPicker::Type::Variable};
};

PickerContext g_picker;

std::optional<std::string> constantAlias(const std::map<int, std::string>& values, int id) {
  if (const auto it = values.find(id); it != values.end() && !it->second.empty()) {
    return it->second;
  }
  return std::nullopt;
}

std::string formatVariableInsert(int id) {
  if (const auto* database = Database::instance(); database && database->gameConstants) {
    if (const auto alias = constantAlias(database->gameConstants->variables, id)) {
      return std::format("VAR_{}", *alias);
    }
  }
  return std::format("$gameVariables.value({})", id);
}

std::string formatSwitchInsert(int id) {
  if (const auto* database = Database::instance(); database && database->gameConstants) {
    if (const auto alias = constantAlias(database->gameConstants->switches, id)) {
      return std::format("SW_{}", *alias);
    }
  }
  return std::format("$gameSwitches.value({})", id);
}

bool canOpenPicker() {
  const auto* database = Database::instance();
  return database && database->system;
}

void openPicker(ScriptTextEditor& editor, VariableSwitchPicker::Type type) {
  const auto* database = Database::instance();
  if (!database || !database->system) {
    return;
  }

  g_picker.editor = &editor;
  g_picker.type = type;
  if (type == VariableSwitchPicker::Type::Variable) {
    g_picker.picker.emplace(type, database->system->variables(), 1);
  } else {
    g_picker.picker.emplace(type, database->system->switches(), 1);
  }
  g_picker.picker->setOpen(true);
}

bool isJsPunctuation(ImWchar character) {
  static bool punctuation[128] = {
      false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
      false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
      false, true,  false, false, false, true,  true,  false, true,  true,  true,  true,  true,  true,  true,  true,
      false, false, false, false, false, false, false, false, false, false, true,  true,  true,  true,  true,  true,
      false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
      false, false, false, false, false, false, false, false, false, false, false, true,  false, true,  true,  false,
      false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
      false, false, false, false, false, false, false, false, false, false, false, true,  true,  true,  true,  false,
  };

  return character < 127 ? punctuation[character] : false;
}

ImGui::TextEditor::Iterator getJsIdentifier(ImGui::TextEditor::Iterator start, ImGui::TextEditor::Iterator end) {
  if (start >= end) {
    return start;
  }

  if (*start == '$') {
    ++start;
    while (start < end && ImGui::TextEditor::CodePoint::isXidContinue(*start)) {
      ++start;
    }
    return start;
  }

  if (ImGui::TextEditor::CodePoint::isXidStart(*start)) {
    ++start;
    while (start < end && ImGui::TextEditor::CodePoint::isXidContinue(*start)) {
      ++start;
    }
  }

  return start;
}

ImGui::TextEditor::Iterator getJsNumber(ImGui::TextEditor::Iterator start, ImGui::TextEditor::Iterator end) {
  if (start >= end) {
    return start;
  }

  auto i = start;
  const ImWchar first = *i;

  if (first == '0') {
    auto next = i;
    ++next;
    if (next < end && (*next == 'x' || *next == 'X')) {
      i = next;
      ++i;
      const auto hexStart = i;
      while (i < end && std::isxdigit(static_cast<unsigned char>(*i))) {
        ++i;
      }
      return i > hexStart ? i : start;
    }
  }

  if (first == '.') {
    auto next = i;
    ++next;
    if (next >= end || !std::isdigit(static_cast<unsigned char>(*next))) {
      return start;
    }
    ++i;
  } else if (!std::isdigit(static_cast<unsigned char>(first))) {
    return start;
  }

  while (i < end && std::isdigit(static_cast<unsigned char>(*i))) {
    ++i;
  }

  if (i < end && *i == '.') {
    ++i;
    while (i < end && std::isdigit(static_cast<unsigned char>(*i))) {
      ++i;
    }
  }

  if (i < end && (*i == 'e' || *i == 'E')) {
    ++i;
    if (i < end && (*i == '+' || *i == '-')) {
      ++i;
    }
    const auto exponentStart = i;
    while (i < end && std::isdigit(static_cast<unsigned char>(*i))) {
      ++i;
    }
    if (i == exponentStart) {
      return start;
    }
  }

  return i > start ? i : start;
}

const ImGui::TextEditor::Language* javascriptLanguage() {
  static bool initialized = false;
  static ImGui::TextEditor::Language language;

  if (!initialized) {
    language.name = "Javascript";
    language.singleLineComment = "//";
    language.commentStart = "/*";
    language.commentEnd = "*/";
    language.hasDoubleQuotedStrings = true;
    language.stringEscape = '\\';

    static constexpr const char* keywords[] = {
        "await",     "break",  "case",    "catch", "class",   "const",   "continue",  "debugger",  "default",    "delete", "do",    "else",
        "enum",      "export", "extends", "false", "finally", "for",     "function",  "if",        "implements", "import", "in",    "instanceof",
        "interface", "let",    "new",     "null",  "package", "private", "protected", "prototype", "public",     "return", "super", "switch",
        "static",    "this",   "throw",   "try",   "true",    "typeof",  "var",       "void",      "while",      "with",   "yield", "console",
    };

    static constexpr const char* identifiers[] = {
        "Math",      "Array",       "string",  "Object", "prototype", "keys",     "values",     "entries", "call",   "apply",   "bind",   "toUpperCase", "toLowerCase", "split",
        "substring", "lastIndexOf", "indexOf", "charAt", "length",    "splice",   "slice",      "join",    "concat", "unshift", "shift",  "pop",         "push",        "abs",
        "ceil",      "floor",       "round",   "max",    "min",       "parseInt", "parseFloat", "Number",  "String", "Boolean", "random", "log",
    };

    for (const auto& keyword : keywords) {
      language.keywords.insert(keyword);
    }
    for (const auto& identifier : identifiers) {
      language.identifiers.insert(identifier);
    }

    language.isPunctuation = isJsPunctuation;
    language.getIdentifier = getJsIdentifier;
    language.getNumber = getJsNumber;
    initialized = true;
  }

  return &language;
}

} // namespace

struct ScriptTextEditor::Impl {
  ImGui::TextEditor editor;
  ImGui::TextEditor::AutoCompleteConfig autocompleteConfig;

  Impl() {
    autocompleteConfig.triggerOnTyping = true;
    autocompleteConfig.triggerOnShortcut = true;
    autocompleteConfig.triggerInComments = false;
    autocompleteConfig.triggerInStrings = false;
    autocompleteConfig.triggerDelay = std::chrono::milliseconds{150};
    // There's nothing to suggest yet
    autocompleteConfig.callback = [](ImGui::TextEditor::AutoCompleteState& state) { state.suggestions.clear(); };
  }

  void insertTextAtCursor(const std::string& text) {
    editor.SetFocus();
    editor.ReplaceTextInCurrentCursor(text);
  }

  void drawToolbar(ScriptTextEditor& owner, bool readOnly) {
    {
      ImGui::HBoxLayout mainLayout("##script_text_editor_toolbar", {-1, 0}, 0);
      ImGui::BeginDisabled(readOnly || !editor.CanUndo());
      if (ImGui::Button(trNOOP("Undo"))) {
        editor.Undo();
      }
      ImGui::EndDisabled();

      ImGui::BeginDisabled(readOnly || !editor.CanRedo());
      if (ImGui::Button(trNOOP("Redo"))) {
        editor.Redo();
      }
      ImGui::EndDisabled();

      ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

      ImGui::BeginDisabled(readOnly);
      if (ImGui::Button(trNOOP("Cut"))) {
        editor.Cut();
      }
      ImGui::EndDisabled();

      if (ImGui::Button(trNOOP("Copy"))) {
        editor.Copy();
      }

      ImGui::BeginDisabled(readOnly);
      if (ImGui::Button(trNOOP("Paste"))) {
        editor.Paste();
      }
      ImGui::EndDisabled();

      ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

      if (ImGui::Button(trNOOP("Find..."))) {
        editor.OpenFindReplaceWindow();
      }

      ImGui::BeginDisabled(readOnly);
      if (ImGui::Button(trNOOP("Comment"))) {
        editor.ToggleComments();
      }
      ImGui::EndDisabled();

      ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

      ImGui::BeginDisabled(readOnly || !canOpenPicker());
      if (ImGui::Button(trNOOP("Insert..."))) {
        ImGui::OpenPopup("##script_insert_popup");
      }
      if (ImGui::BeginPopup("##script_insert_popup")) {
        if (ImGui::MenuItem(trNOOP("Variable"))) {
          openPicker(owner, VariableSwitchPicker::Type::Variable);
        }
        if (ImGui::MenuItem(trNOOP("Switch"))) {
          openPicker(owner, VariableSwitchPicker::Type::Switch);
        }
        ImGui::EndPopup();
      }
      ImGui::EndDisabled();

      ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

      bool showLineNumbers = SettingsManager::instance().getValue("scriptEditor/showLineNumbers", true);
      if (ImGui::Checkbox(trNOOP("Line #"), &showLineNumbers)) {
        SettingsManager::instance().setValue("scriptEditor/showLineNumbers", showLineNumbers);
        editor.SetShowLineNumbersEnabled(showLineNumbers);
        App::APP->serializeSettings();
      }
    }
  }

  void applyDefaults() { editor.SetShowLineNumbersEnabled(SettingsManager::instance().getValue("scriptEditor/showLineNumbers", true)); }
};

ScriptTextEditor::ScriptTextEditor()
: m_impl(std::make_unique<Impl>()) {}

ScriptTextEditor::~ScriptTextEditor() = default;

ScriptTextEditor::ScriptTextEditor(ScriptTextEditor&& other) noexcept
: m_impl(std::move(other.m_impl)) {}

ScriptTextEditor& ScriptTextEditor::operator=(ScriptTextEditor&& other) noexcept {
  m_impl = std::move(other.m_impl);
  return *this;
}

void ScriptTextEditor::SetupJavascript() {
  m_impl->editor.SetLanguage(javascriptLanguage());
  m_impl->editor.SetAutoCompleteConfig(&m_impl->autocompleteConfig);
  m_impl->applyDefaults();
}

void ScriptTextEditor::SetText(const std::string& text) { m_impl->editor.SetText(text); }

std::string ScriptTextEditor::GetText() const { return m_impl->editor.GetText(); }

void ScriptTextEditor::SetReadOnlyEnabled(bool enabled) { m_impl->editor.SetReadOnlyEnabled(enabled); }

void ScriptTextEditor::insertAtCursor(const std::string& text) { m_impl->insertTextAtCursor(text); }

void ScriptTextEditor::DrawPanel(const char* editorId, bool readOnly, bool border, float bottomReserved) {
  m_impl->drawToolbar(*this, readOnly);
  const float bodyHeight = std::max(0.f, ImGui::GetContentRegionAvail().y - bottomReserved);
  ImGui::PushFont(App::APP->getMonoFont());
  m_impl->editor.Render(editorId, {0, bodyHeight}, border);
  ImGui::PopFont();
}

void ScriptTextEditor::DrawPickers() {
  if (!g_picker.picker) {
    return;
  }

  const auto [closed, confirmed] = g_picker.picker->draw();
  if (!closed) {
    return;
  }

  if (confirmed && g_picker.editor) {
    const int id = g_picker.picker->selection();
    const std::string insert = g_picker.type == VariableSwitchPicker::Type::Variable ? formatVariableInsert(id) : formatSwitchInsert(id);
    g_picker.editor->insertAtCursor(insert);
  }

  g_picker.picker.reset();
  g_picker.editor = nullptr;
}
