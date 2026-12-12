#pragma once

#include "Editor/Scripting/Plugins/PluginInfo.hpp"

#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <unordered_map>
class asITypeInfo;
class asIScriptFunction;
class asIScriptModule;
class asIScriptObject;
class EditorPlugin {
public:
  using PluginInfo = ::PluginInfo;

  EditorPlugin() = default;

  bool load(const std::filesystem::path& pluginBasedir, const PluginInfo& info);

  void callInitialize();
  void callDraw() const;
  void callShutdown();

private:
  asIScriptModule* m_module = nullptr;
  asITypeInfo* m_typeInfo = nullptr;
  asIScriptObject* m_object = nullptr;
  asIScriptFunction* m_initializeFunction = nullptr;
  asIScriptFunction* m_drawFunction = nullptr;
  asIScriptFunction* m_shutdownFunction = nullptr;
  bool m_initialized = false;
};
