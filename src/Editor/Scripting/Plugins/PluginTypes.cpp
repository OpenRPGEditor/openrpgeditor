#include "Editor/Scripting/Plugins/PluginTypes.hpp"

#include <angelscript.h>
#include <utility>

namespace ore::script {
namespace {
std::string text(const char* value) {
  return value ? value : "";
}

std::string typeName(const asIScriptEngine& engine, int id) {
  auto type = text(engine.GetTypeDeclaration(id, true));
  if (type.starts_with("const ")) {
    type.erase(0, 6);
  }

  if (type.ends_with('@')) {
    type.pop_back();
  }

  while (type.ends_with("[]")) {
    type = "array<" + type.substr(0, type.size() - 2) + ">";
  }

  return type;
}

void addNamespace(ScriptTypes& types, std::string_view scope) {
  size_t start{};
  for (;;) {
    const auto end = scope.find("::", start);
    const auto name = scope.substr(start, end - start);
    if (name.empty()) {
      return;
    }

    const auto owner = start ? scope.substr(0, start - 2) : std::string_view{};
    const std::string full(scope.substr(0, end));
    types.add(owner, std::string(name), full, "namespace " + full);
    if (end == scope.npos) {
      return;
    }

    start = end + 2;
  }
}

std::string object(ScriptTypes& types, const asITypeInfo& info) {
  const auto scope = text(info.GetNamespace());
  addNamespace(types, scope);
  const auto name = text(info.GetName());
  const auto type = scope.empty() ? name : scope + "::" + name;
  types.add(scope, name, type, type);
  return type;
}

void function(ScriptTypes& types, const asIScriptEngine& engine, std::string_view owner, const asIScriptFunction* method) {
  if (!method || method->IsPrivate() || method->IsProtected()) {
    return;
  }

  auto name = text(method->GetName());
  if (name.starts_with("op") && name.size() > 2 && name[2] >= 'A' && name[2] <= 'Z') {
    return;
  }

  auto type = typeName(engine, method->GetReturnTypeId());
  if (method->IsProperty() && name.starts_with("get_")) {
    types.add(owner, name.substr(4), std::move(type));
  } else if (!method->IsProperty()) {
    auto signature = text(method->GetDeclaration(true, true, true));
    types.add(owner, std::move(name), std::move(type), std::move(signature));
  }
}
} // namespace

ScriptTypes pluginTypes(const asIScriptEngine& engine, std::string_view core) {
  ScriptTypes types;
  for (asUINT index = 0; index < engine.GetGlobalFunctionCount(); ++index) {
    const auto* method = engine.GetGlobalFunctionByIndex(index);
    if (method) {
      const auto scope = text(method->GetNamespace());
      addNamespace(types, scope);
      function(types, engine, scope, method);
    }
  }

  for (asUINT index = 0; index < engine.GetGlobalPropertyCount(); ++index) {
    const char* name{};
    const char* space{};
    int type{};
    if (engine.GetGlobalPropertyByIndex(index, &name, &space, &type) >= 0) {
      const auto scope = text(space);
      addNamespace(types, scope);
      types.add(scope, text(name), typeName(engine, type));
    }
  }

  for (asUINT index = 0; index < engine.GetEnumCount(); ++index) {
    const auto* info = engine.GetEnumByIndex(index);
    if (!info) {
      continue;
    }

    const auto owner = object(types, *info);
    for (asUINT item = 0; item < info->GetEnumValueCount(); ++item) {
      asINT64 value{};
      const auto name = text(info->GetEnumValueByIndex(item, &value));
      types.add(owner, name, owner, owner + "::" + name);
      types.add(text(info->GetNamespace()), name, owner, owner + "::" + name);
    }
  }

  for (asUINT index = 0; index < engine.GetObjectTypeCount(); ++index) {
    const auto* info = engine.GetObjectTypeByIndex(index);
    if (!info) {
      continue;
    }

    const auto owner = object(types, *info);
    if (const auto* base = info->GetBaseType()) {
      types.inherit(owner, typeName(engine, base->GetTypeId()));
    }

    for (asUINT field = 0; field < info->GetPropertyCount(); ++field) {
      const char* name{};
      int type{};
      bool hidden{};
      bool restricted{};
      if (info->GetProperty(field, &name, &type, &hidden, &restricted) >= 0 && !hidden && !restricted) {
        types.add(owner, text(name), typeName(engine, type));
      }
    }

    for (asUINT method = 0; method < info->GetMethodCount(); ++method) {
      function(types, engine, owner, info->GetMethodByIndex(method));
    }
  }

  types.include(core);
  return types;
}
} // namespace ore::script
