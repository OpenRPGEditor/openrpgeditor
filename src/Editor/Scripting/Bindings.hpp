#pragma once
#include <angelscript.h>
#include <initializer_list>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace ore::script {
// Specialize Type<T> with a static NAME for each application type registered with AngelScript.
template <class T>
struct Type;

template <>
struct Type<void> {
  static constexpr auto NAME = "void";
};

template <>
struct Type<bool> {
  static constexpr auto NAME = "bool";
};

template <>
struct Type<int> {
  static constexpr auto NAME = "int";
};

template <>
struct Type<unsigned> {
  static constexpr auto NAME = "uint";
};

template <>
struct Type<float> {
  static constexpr auto NAME = "float";
};

template <>
struct Type<double> {
  static constexpr auto NAME = "double";
};

template <>
struct Type<std::string> {
  static constexpr auto NAME = "string";
};

template <class T>
[[nodiscard]] constexpr const auto& bindingName() {
  if constexpr (requires { Type<T>::NAME; }) {
    return Type<T>::NAME;
  } else {
    // Older external registrations expose the spelling through name.
    return Type<T>::name;
  }
}

template <class T>
struct Type<const T&> {
  static inline const std::string NAME = "const " + std::string(bindingName<T>()) + " &in";
};

class Bindings {
public:
  explicit Bindings(asIScriptEngine& engine, std::string space = {})
  : m_engine(engine)
  , m_space(std::move(space)) {}

  [[nodiscard]] bool valid() const {
    return m_error->empty();
  }

  [[nodiscard]] const std::string& error() const {
    return *m_error;
  }

  [[nodiscard]] Bindings scope(const std::string& name) const {
    auto child = *this;
    child.m_space = m_space.empty() ? name : m_space + "::" + name;
    return child;
  }

  template <class Enum>
    requires std::is_enum_v<Enum>
  Bindings& enumeration(const std::string& name, std::initializer_list<std::pair<const char*, Enum>> values) {
    if (!valid()) {
      return *this;
    }

    const std::string previous = m_engine.GetDefaultNamespace();
    int result = m_engine.SetDefaultNamespace(m_space.c_str());
    if (result >= 0) {
      result = m_engine.RegisterEnum(name.c_str());
    }

    for (const auto& [key, value] : values) {
      if (result < 0) {
        break;
      }

      result = m_engine.RegisterEnumValue(name.c_str(), key, static_cast<int>(value));
    }

    m_engine.SetDefaultNamespace(previous.c_str());
    if (result < 0) {
      *m_error = "Cannot bind " + m_space + "::" + name + " (AngelScript " + std::to_string(result) + ")";
    }

    return *this;
  }

  template <class R, class... Args>
  Bindings& function(const std::string& name, R (*fn)(Args...)) {
    return add(signature<R, Args...>(name), asFunctionPtr(fn), asCALL_CDECL, nullptr);
  }

  // The receiver must outlive the script engine.
  template <class C, class R, class... Args>
  Bindings& method(const std::string& name, C& instance, R (C::*fn)(Args...)) {
    return add(signature<R, Args...>(name), asSMethodPtr<sizeof(fn)>::Convert(fn), asCALL_THISCALL_ASGLOBAL, &instance);
  }

  template <class C, class R, class... Args>
  Bindings& method(const std::string& name, C& instance, R (C::*fn)(Args...) const) {
    return add(signature<R, Args...>(name), asSMethodPtr<sizeof(fn)>::Convert(fn), asCALL_THISCALL_ASGLOBAL, &instance);
  }

private:
  template <class R, class... Args>
  static std::string signature(const std::string& name) {
    std::string params;
    ((params += (params.empty() ? "" : ", ") + std::string(bindingName<Args>())), ...);
    return std::string(bindingName<R>()) + " " + name + "(" + params + ")";
  }

  Bindings& add(const std::string& declaration, const asSFuncPtr& fn, asDWORD convention, void* receiver) {
    if (!valid()) {
      return *this;
    }

    const std::string previous = m_engine.GetDefaultNamespace();
    int result = m_engine.SetDefaultNamespace(m_space.c_str());
    if (result >= 0) {
      result = m_engine.RegisterGlobalFunction(declaration.c_str(), fn, convention, receiver);
    }

    m_engine.SetDefaultNamespace(previous.c_str());
    if (result < 0) {
      *m_error = ("Cannot bind " + m_space + "::" + declaration + " (AngelScript " + std::to_string(result) + ")");
    }

    return *this;
  }

  asIScriptEngine& m_engine;
  std::string m_space;
  std::shared_ptr<std::string> m_error = std::make_shared<std::string>();
};
} // namespace ore::script
