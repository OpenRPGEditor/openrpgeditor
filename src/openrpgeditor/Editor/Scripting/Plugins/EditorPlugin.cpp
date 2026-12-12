#include "Editor/Scripting/Plugins/EditorPlugin.hpp"
#include "Editor/Scripting/ScriptEngine.hpp"

#include "angelscript.h"
#include "Editor/Scripting/ByteCodeStream.hpp"

#include <nlohmann/json.hpp>

bool EditorPlugin::load(const std::filesystem::path& pluginBasedir, const PluginInfo& info) {
#if !ORE_DISABLE_SCRIPTING
  std::filesystem::path binFilename = info.mainScript;
  binFilename.replace_extension("plug");
  std::filesystem::path scriptFilename = info.mainScript;
  scriptFilename.replace_extension("as");

  bool saveBinary = false;
  if (info.compiled && exists(pluginBasedir / "bin" / binFilename)) {
    ByteCodeReader reader((pluginBasedir / "bin" / binFilename).generic_string());
    m_module = ScriptEngine::instance().createModule(info.identifier, reader);
  } else {
#ifndef NDEBUG
    saveBinary = true;
#else
    saveBinary = info.compiled;
#endif
  }
  if (!m_module && exists(pluginBasedir / "src" / scriptFilename)) {
    m_module = ScriptEngine::instance().createModule(info.identifier, pluginBasedir / "src" / scriptFilename);
    if (saveBinary && m_module) {
      ByteCodeWriter writer((pluginBasedir / "bin" / binFilename).generic_string());
      m_module->SaveByteCode(&writer, true);
    }
  }

  if (m_module) {
    m_initializeFunction = m_module->GetFunctionByDecl("void initialize()");
    m_drawFunction = m_module->GetFunctionByDecl("void draw()");
    m_shutdownFunction = m_module->GetFunctionByDecl("void shutdown()");
    return true;
  }
#endif
  return false;
}

void EditorPlugin::callInitialize() {
#if !ORE_DISABLE_SCRIPTING
  if (!m_initializeFunction) {
    return;
  }
  m_module->BindAllImportedFunctions();
  if (!m_initialized) {
    if (const auto ctx = ScriptEngine::instance().prepareContextFromPool(m_initializeFunction)) {
      ScriptEngine::executeCall(ctx);
      ScriptEngine::instance().returnContextToPool(ctx);
    }
    m_initialized = true;
  }
#endif
}
void EditorPlugin::callDraw() const {
#if !ORE_DISABLE_SCRIPTING
  if (!m_drawFunction || !m_initialized) {
    return;
  }
  if (const auto ctx = ScriptEngine::instance().prepareContextFromPool(m_drawFunction)) {
    ScriptEngine::executeCall(ctx);
    ScriptEngine::instance().returnContextToPool(ctx);
  }
#endif
}

void EditorPlugin::callShutdown() {
#if !ORE_DISABLE_SCRIPTING
  m_initialized = false;
  if (!m_shutdownFunction) {
    return;
  }
  if (const auto ctx = ScriptEngine::instance().prepareContextFromPool(m_shutdownFunction)) {
    ScriptEngine::executeCall(ctx);
    ScriptEngine::instance().returnContextToPool(ctx);
  }
#endif
}
