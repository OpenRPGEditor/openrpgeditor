#include "Editor/Scripting/Plugins/PluginExtensions.hpp"

#include "Database/EventCommands/Plugin.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <scriptarray/scriptarray.h>

#include <algorithm>
#include <format>

ScriptDatabaseTab::ScriptDatabaseTab(PluginHost& host, ScriptObject object, const std::string& plugin)
: m_host(host)
, m_object(std::move(object))
, m_title(m_host.callString(m_object, "string title() const"))
, m_id(std::format("{}:{}", plugin, m_object.get()->GetObjectType()->GetName())) {
  if (m_title.empty()) {
    m_title = m_object.get()->GetObjectType()->GetName();
  }
}

void ScriptDatabaseTab::draw() { m_host.callDrawing(m_object, "void draw()"); }
void ScriptDatabaseTab::onApplied() { m_host.call(m_object, "void save()"); }
void ScriptDatabaseTab::onCancelled() { m_host.call(m_object, "void revert()"); }

std::string ScriptPluginCommandEditor::summary(PluginCommandMZ& command) const { return m_host.callString(m_object, "string summary(PluginCommand@ command)", &command); }
void ScriptPluginCommandEditor::edit(PluginCommandMZ& command) const { m_host.callDrawing(m_object, "void edit(PluginCommand@ command)", &command); }

PluginExtensions::PluginExtensions(PluginHost& host)
: m_host(host) {
  m_host.setDrawingRecovery([this] { recoverGroupBoxes(); });
  m_host.setAfterDrawing([this](const bool ok) { afterDrawing(ok); });
}

std::vector<IDBEditorTab*> PluginExtensions::databaseTabs() const {
  std::vector<IDBEditorTab*> tabs;
  for (const auto& tab : m_databaseTabs) {
    tabs.push_back(tab.extension.get());
  }
  return tabs;
}

void PluginExtensions::removeExtensionsOf(const std::string& plugin) {
  std::erase_if(m_databaseTabs, [&](const Owned<ScriptDatabaseTab>& tab) { return tab.plugin == plugin; });
  std::erase_if(m_pluginCommands, [&](const auto& entry) { return entry.second.plugin == plugin; });
}

const ScriptPluginCommandEditor* PluginExtensions::pluginCommandEditor(const std::string& pluginName, const std::string& commandName) const {
  const auto it = m_pluginCommands.find({pluginName, commandName});
  return it == m_pluginCommands.end() ? nullptr : it->second.extension.get();
}

void PluginExtensions::addPluginCommand(const std::string& pluginName, const std::string& commandName, asIScriptObject* editor) {
  if (!editor) {
    return;
  }
  ScriptObject object = ScriptObject::adopt(editor);
  const std::string plugin = PluginHost::runningPlugin();
  const auto key = std::make_pair(pluginName, commandName);
  if (const auto it = m_pluginCommands.find(key); it != m_pluginCommands.end() && it->second.plugin != plugin) {
    m_host.log().add(PluginLog::Level::Warning, PluginLog::Source::Script, plugin, std::format("Replaces the editor {} added for {}: {}", it->second.plugin, pluginName, commandName),
                     PluginHost::runningLocation());
  }
  m_pluginCommands[key] = {plugin, std::make_shared<ScriptPluginCommandEditor>(m_host, std::move(object))};
}

void PluginExtensions::addDatabaseTab(asIScriptObject* tab) {
  if (!tab) {
    return;
  }
  const std::string plugin = PluginHost::runningPlugin();
  // The handle's reference is the tab's from here on
  m_databaseTabs.push_back({plugin, std::make_shared<ScriptDatabaseTab>(m_host, ScriptObject::adopt(tab), plugin)});
}

bool PluginExtensions::beginGroupBox(const std::string& title) {
  auto groupBox = std::make_unique<GroupBox>(title, std::format("##script_group_box_{}", m_openGroupBoxes.size()), ImVec2{-1, 0});
  groupBox->begin();
  OpenGroupBox& open = m_openGroupBoxes.emplace_back(std::move(groupBox));
  ImGui::ErrorRecoveryStoreState(&open.state);
  // Always ended with endGroupBox(), whether its contents are drawn or not
  return true;
}

void PluginExtensions::endGroupBox() {
  if (m_openGroupBoxes.empty()) {
    m_host.log().add(PluginLog::Level::Warning, PluginLog::Source::Script, PluginHost::runningPlugin(), "ui::endGroupBox() without a ui::beginGroupBox()", PluginHost::runningLocation());
    return;
  }
  m_openGroupBoxes.back().groupBox->end();
  m_openGroupBoxes.pop_back();
}

void PluginExtensions::recoverGroupBoxes() {
  while (!m_openGroupBoxes.empty()) {
    OpenGroupBox& open = m_openGroupBoxes.back();
    ImGui::ErrorRecoveryTryToRecoverState(&open.state);
    open.groupBox->end();
    m_openGroupBoxes.pop_back();
  }
}

void PluginExtensions::afterDrawing(const bool ok) {
  if (ok && !m_openGroupBoxes.empty()) {
    m_host.log().add(PluginLog::Level::Warning, PluginLog::Source::Script, "", std::format("{} ui::beginGroupBox() left without a ui::endGroupBox()", m_openGroupBoxes.size()));
    while (!m_openGroupBoxes.empty()) {
      m_openGroupBoxes.back().groupBox->end();
      m_openGroupBoxes.pop_back();
    }
  }
}

namespace {
// ui:: The editor's widgets. Fields show their label above them, as the editor's dialogs do, and fill the width.
void fieldLabel(const std::string& label) {
  if (!label.empty()) {
    ImGui::TextUnformatted(label.c_str());
  }
  ImGui::SetNextItemWidth(-1);
}
std::string fieldId(const std::string& label) { return "##" + label; }

void uiLabel(const std::string& text) { ImGui::TextWrapped("%s", text.c_str()); }
std::string uiTextField(const std::string& label, const std::string& value) {
  std::string edited = value;
  fieldLabel(label);
  ImGui::InputText(fieldId(label).c_str(), &edited);
  return edited;
}
std::string uiTextArea(const std::string& label, const std::string& value, const int lines) {
  std::string edited = value;
  fieldLabel(label);
  ImGui::InputTextMultiline(fieldId(label).c_str(), &edited, {-1, ImGui::GetTextLineHeight() * static_cast<float>(std::max(lines, 1)) + ImGui::GetStyle().FramePadding.y * 2});
  return edited;
}
int uiIntField(const std::string& label, const int value, const int min, const int max) {
  int edited = value;
  fieldLabel(label);
  if (ImGui::SpinInt(fieldId(label).c_str(), &edited)) {
    edited = std::clamp(edited, min, max);
  }
  return edited;
}
bool uiCheckbox(const std::string& label, const bool value) {
  bool edited = value;
  ImGui::Checkbox(label.c_str(), &edited);
  return edited;
}
int uiCombo(const std::string& label, const int index, const CScriptArray* items) {
  int edited = index;
  fieldLabel(label);
  const int count = items ? static_cast<int>(items->GetSize()) : 0;
  const auto item = [items](const int i) { return static_cast<const std::string*>(items->At(i))->c_str(); };
  if (ImGui::BeginCombo(fieldId(label).c_str(), index >= 0 && index < count ? item(index) : "")) {
    for (int i = 0; i < count; ++i) {
      if (ImGui::Selectable(item(i), i == index)) {
        edited = i;
      }
    }
    ImGui::EndCombo();
  }
  return edited;
}
// Whether the last field changed its value this frame
bool uiEdited() { return ImGui::IsItemEdited(); }
bool uiSelectable(const std::string& label, const bool selected) { return ImGui::Selectable(label.c_str(), selected); }
bool uiButton(const std::string& label) { return ImGui::Button(label.c_str()); }
void uiSameLine() { ImGui::SameLine(); }
void uiSeparator() { ImGui::Separator(); }

// PluginCommand: an MZ plugin command, owned by the event it's in
std::string commandPluginName(const PluginCommandMZ* command) { return command->pluginName; }
std::string commandName(const PluginCommandMZ* command) { return command->commandName; }
} // namespace

bool PluginExtensions::registerBindings(asIScriptEngine* engine) {
  int r = engine->SetDefaultNamespace("ui");
  const auto global = [&](const char* declaration, const asSFuncPtr& function) {
    if (r >= 0) {
      r = engine->RegisterGlobalFunction(declaration, function, asCALL_CDECL);
    }
  };
  global("void label(const string &in text)", asFUNCTION(uiLabel));
  global("string textField(const string &in label, const string &in value)", asFUNCTION(uiTextField));
  global("string textArea(const string &in label, const string &in value, int lines = 4)", asFUNCTION(uiTextArea));
  global("int intField(const string &in label, int value, int min = -2147483648, int max = 2147483647)", asFUNCTION(uiIntField));
  global("bool checkbox(const string &in label, bool value)", asFUNCTION(uiCheckbox));
  global("int combo(const string &in label, int index, const array<string>@ items)", asFUNCTION(uiCombo));
  global("bool edited()", asFUNCTION(uiEdited));
  global("bool selectable(const string &in label, bool selected)", asFUNCTION(uiSelectable));
  global("bool button(const string &in label)", asFUNCTION(uiButton));
  global("void sameLine()", asFUNCTION(uiSameLine));
  global("void separator()", asFUNCTION(uiSeparator));
  if (r >= 0) {
    r = engine->RegisterGlobalFunction("bool beginGroupBox(const string &in title)", asMETHOD(PluginExtensions, beginGroupBox), asCALL_THISCALL_ASGLOBAL, this);
  }
  if (r >= 0) {
    r = engine->RegisterGlobalFunction("void endGroupBox()", asMETHOD(PluginExtensions, endGroupBox), asCALL_THISCALL_ASGLOBAL, this);
  }
  if (r >= 0) {
    r = engine->SetDefaultNamespace("");
  }

  // The interface a plugin's database tab implements. save() is the database editor's OK and Apply, revert() its Cancel.
  if (r >= 0) {
    r = engine->RegisterInterface("IScriptableDatabaseTab");
  }
  for (const char* method : {"string title() const", "void draw()", "void save()", "void revert()"}) {
    if (r >= 0) {
      r = engine->RegisterInterfaceMethod("IScriptableDatabaseTab", method);
    }
  }

  // An MZ plugin command and its arguments, which the editor owns while it's edited. Arguments are strings, as the game
  // gets them; lists and structs are JSON text.
  if (r >= 0) {
    r = engine->RegisterObjectType("PluginCommand", 0, asOBJ_REF | asOBJ_NOCOUNT);
  }
  if (r >= 0) {
    r = engine->RegisterObjectMethod("PluginCommand", "string get_pluginName() const property", asFUNCTION(commandPluginName), asCALL_CDECL_OBJLAST);
  }
  if (r >= 0) {
    r = engine->RegisterObjectMethod("PluginCommand", "string get_commandName() const property", asFUNCTION(commandName), asCALL_CDECL_OBJLAST);
  }
  if (r >= 0) {
    r = engine->RegisterObjectMethod("PluginCommand", "string argument(const string &in name) const", asMETHOD(PluginCommandMZ, argument), asCALL_THISCALL);
  }
  if (r >= 0) {
    r = engine->RegisterObjectMethod("PluginCommand", "void setArgument(const string &in name, const string &in value)", asMETHOD(PluginCommandMZ, setArgument), asCALL_THISCALL);
  }
  // The editor for a game plugin's command: summary() gives the lines shown under it in the command list, and edit()
  // draws its arguments in the Plugin Command dialog
  if (r >= 0) {
    r = engine->RegisterInterface("IScriptablePluginCommand");
  }
  for (const char* method : {"string summary(PluginCommand@ command)", "void edit(PluginCommand@ command)"}) {
    if (r >= 0) {
      r = engine->RegisterInterfaceMethod("IScriptablePluginCommand", method);
    }
  }

  // The editor, as plugins reach it: owned by the editor, so scripts never keep it alive or free it
  if (r >= 0) {
    r = engine->RegisterObjectType("Editor", 0, asOBJ_REF | asOBJ_NOCOUNT);
  }
  if (r >= 0) {
    r = engine->RegisterObjectMethod("Editor", "void addDatabaseTab(IScriptableDatabaseTab@ tab)", asMETHOD(PluginExtensions, addDatabaseTab), asCALL_THISCALL);
  }
  if (r >= 0) {
    r = engine->RegisterObjectMethod("Editor", "void addPluginCommand(const string &in pluginName, const string &in commandName, IScriptablePluginCommand@ editor)",
                                     asMETHOD(PluginExtensions, addPluginCommand), asCALL_THISCALL);
  }
  if (r >= 0) {
    r = engine->RegisterGlobalProperty("Editor editor", this);
  }
  return r >= 0;
}
