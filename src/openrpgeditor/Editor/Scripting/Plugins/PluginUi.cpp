#include "Editor/Scripting/Plugins/PluginUi.hpp"

#include "Editor/Scripting/Bindings.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"

#include <chrono>
#include <nlohmann/json.hpp>
#include <scriptstdstring/scriptstdstring.h>

namespace ore::script {
namespace {
using Json = nlohmann::ordered_json;
using Clock = std::chrono::steady_clock;

void compilerMessage(const asSMessageInfo* message, void* param) {
  auto& bag = *static_cast<glacier::DiagnosticBag*>(param);
  using enum glacier::Diagnostic::Severity;
  const auto level = message->type == asMSGTYPE_ERROR ? Error : message->type == asMSGTYPE_WARNING ? Warning : Info;
  bag.add(level, std::format("{} ({}, {}) {}", message->section ? message->section : "", message->row, message->col, message->message));
}

void checkDeadline(asIScriptContext* context, void* param) {
  if (Clock::now() >= *static_cast<const Clock::time_point*>(param))
    context->Abort();
}
} // namespace

class PluginUi::Session {
public:
  explicit Session(PluginUi& panel)
  : m_panel(panel)
  , m_diagnostics(panel.diagnostics()) {}

  ~Session() {
    if (m_context)
      m_context->Release();
    if (m_engine)
      m_engine->ShutDownAndRelease();
  }

  bool build(std::string_view source, const RegisterBindings& registerBindings) {
    m_engine = asCreateScriptEngine();
    if (!m_engine || m_engine->SetMessageCallback(asFUNCTION(compilerMessage), &m_diagnostics, asCALL_CDECL) < 0 || m_engine->SetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false) < 0)
      return fail("Could not initialize the plugin script engine");

    RegisterStdString(m_engine);
    Bindings api(*m_engine);
    api.scope("ui")
        .method("load", *this, &Session::load)
        .method("beginRow", *this, &Session::beginRow)
        .method("endRow", *this, &Session::endRow)
        .method("label", *this, &Session::label)
        .method("button", *this, &Session::button)
        .method("checkBox", *this, &Session::checkBox)
        .method("lineEdit", *this, &Session::lineEdit)
        .method("value", *this, &Session::value)
        .method("setValue", *this, &Session::setValue);
    if (registerBindings)
      registerBindings(api);
    if (!api.valid())
      return fail(api.error());

    auto* module = m_engine->GetModule("plugin", asGM_ALWAYS_CREATE);
    if (!module || source.empty() || module->AddScriptSection("plugin", source.data(), source.size()) < 0 || module->Build() < 0)
      return m_diagnostics.hasErrors() ? false : fail("Could not compile the plugin");

    auto* buildUi = module->GetFunctionByDecl("void buildUi()");
    if (!buildUi)
      return fail("The plugin must define void buildUi()");
    m_handler = module->GetFunctionByDecl("void onUiEvent(const string &in, const string &in, const string &in)");
    if (!m_handler && module->GetFunctionByName("onUiEvent"))
      return fail("Expected void onUiEvent(const string &in id, const string &in action, const string &in value)");

    m_context = m_engine->CreateContext();
    if (!m_context || m_context->SetLineCallback(asFUNCTION(checkDeadline), &m_deadline, asCALL_CDECL) < 0)
      return fail("Could not create the plugin script context");

    // Global initializers must run under the same time limit as buildUi and event callbacks.
    m_deadline = Clock::now() + std::chrono::milliseconds(250);
    if (module->ResetGlobalVars(m_context) < 0 || m_context->Prepare(buildUi) < 0)
      return fail("Could not initialize the plugin");
    m_building = true;
    const bool built = execute();
    m_building = false;
    if (!built || m_diagnostics.hasErrors())
      return false;
    if (m_row)
      return fail("Unclosed ui::beginRow()");
    if (m_json.empty() && m_items.empty())
      return fail("buildUi did not supply a layout");
    return true;
  }

  std::string layout() {
    if (!m_json.empty())
      return std::move(m_json);
    Json root{{"type", "VBox"}, {"children", std::move(m_items)}};
    return root.dump(2, ' ', false, Json::error_handler_t::replace);
  }

  void dispatch(glacier::JsonLayoutEvent event) {
    if (!m_handler)
      return;
    m_dispatching = true;
    if (m_context->Prepare(m_handler) < 0 || m_context->SetArgObject(0, &event.id) < 0 || m_context->SetArgObject(1, &event.action) < 0 || m_context->SetArgObject(2, &event.value) < 0 || !execute()) {
      // Stop dispatching to a broken handler until the developer reloads the plugin.
      m_handler = nullptr;
      m_diagnostics.error("Disabled onUiEvent after handling '{}'", event.id);
    }
    m_dispatching = false;
  }

private:
  bool fail(std::string_view message) {
    if (m_context && m_context->GetState() == asEXECUTION_ACTIVE)
      m_context->Abort();
    m_diagnostics.error("{}", message);
    return false;
  }

  bool execute() {
    m_deadline = Clock::now() + std::chrono::milliseconds(250);
    const int status = m_context->Execute();
    if (status == asEXECUTION_FINISHED)
      return true;
    if (status == asEXECUTION_ABORTED)
      return fail("Plugin exceeded the execution time limit");
    const auto* message = m_context->GetExceptionString();
    m_diagnostics.error("Plugin stopped at line {} ({})", m_context->GetExceptionLineNumber(), message ? message : "execution failed");
    return false;
  }

  void load(const std::string& json) {
    if (!m_building || !m_json.empty() || !m_items.empty() || json.empty()) {
      fail("Use ui::load once in buildUi or construct the layout with controls");
      return;
    }
    m_json = json;
  }

  bool canAppend() {
    if (!m_building || !m_json.empty())
      return fail("Controls can only be added during an imperative buildUi");
    if (++m_nodes > 1024)
      return fail("Plugin layout exceeds the control limit");
    return true;
  }

  void beginRow() {
    if (m_row) {
      fail("Close the current row before starting another");
      return;
    }
    if (canAppend()) {
      m_items.push_back({{"type", "HBox"}, {"children", Json::array()}});
      m_row = true;
    }
  }

  void endRow() {
    if (!m_row)
      fail("ui::endRow without ui::beginRow");
    m_row = false;
  }

  void append(Json control) {
    if (canAppend()) {
      auto& items = m_row ? m_items.back()["children"] : m_items;
      items.push_back(std::move(control));
    }
  }

  void label(const std::string& id, const std::string& text) { append({{"type", "Label"}, {"id", id}, {"text", text}}); }
  void button(const std::string& id, const std::string& text) { append({{"type", "PushButton"}, {"id", id}, {"text", text}}); }
  void checkBox(const std::string& id, const std::string& text, bool checked) { append({{"type", "CheckBox"}, {"id", id}, {"text", text}, {"checked", checked}}); }
  void lineEdit(const std::string& id, const std::string& text) { append({{"type", "LineEdit"}, {"id", id}, {"text", text}}); }
  std::string value(const std::string& id) const { return m_dispatching ? m_panel.view().value(id) : std::string{}; }
  bool setValue(const std::string& id, const std::string& value) { return m_dispatching && m_panel.view().setValue(id, value); }

  PluginUi& m_panel;
  glacier::DiagnosticBag& m_diagnostics;
  asIScriptEngine* m_engine{};
  asIScriptContext* m_context{};
  asIScriptFunction* m_handler{};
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
    if (!m_session || m_running)
      return;
    m_running = true;
    m_session->dispatch(event);
    m_running = false;
  });
}

PluginUi::~PluginUi() {
  m_running = true;
  m_session.reset();
}

bool PluginUi::loadScript(std::string_view source, const RegisterBindings& registerBindings) {
  if (m_running)
    return false;
  m_diagnostics.clear();
  m_running = true;
  auto next = std::make_unique<Session>(*this);
  bool loaded = next->build(source, registerBindings);
  if (loaded) {
    auto json = next->layout();
    loaded = m_view->load(json, m_diagnostics);
    if (loaded) {
      m_session = std::move(next);
      m_source = std::move(json);
      if (isEditing())
        m_editor->setSource(m_source);
    }
  }
  next.reset();
  m_running = false;
  return loaded;
}

bool PluginUi::loadLayout(std::string_view json) {
  if (m_running)
    return false;
  m_diagnostics.clear();
  if (!m_view->load(json, m_diagnostics))
    return false;
  m_source = json;
  if (isEditing())
    m_editor->setSource(m_source);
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

bool PluginUi::isEditing() const { return m_editor && m_editor->isVisible(); }

bool PluginUi::setEditing(bool editing) {
  if (m_running)
    return false;
  if (isEditing() == editing)
    return true;
  if (editing) {
    if (!m_source.empty())
      editor().setSource(m_source);
  } else {
    m_diagnostics.clear();
    if (!m_view->load(m_editor->source(), m_diagnostics))
      return false;
    m_source = m_editor->source();
  }
  editor().setVisible(editing);
  m_view->setVisible(!editing);
  return true;
}

std::string_view PluginUi::source() const { return isEditing() ? m_editor->source() : m_source; }

void PluginUi::setGeometry(const glacier::Rect& rect) {
  Widget::setGeometry(rect);
  m_view->setGeometry(contentsRect());
  if (m_editor)
    m_editor->setGeometry(contentsRect());
}

bool PluginUi::handleEvent(const glacier::render::InputEvent& event) {
  if (!isVisible() || !isEnabled() || m_running)
    return false;
  return isEditing() ? m_editor->handleEvent(event) : m_view->handleEvent(event);
}
} // namespace ore::script
