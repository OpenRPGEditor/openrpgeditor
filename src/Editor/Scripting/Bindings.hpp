#pragma once
#include <angelscript.h>
#include <memory>
#include <string>
#include <type_traits>

namespace ore::script {
// Specialize for application types registered with AngelScript.
template <class T>
struct Type;

template <>
struct Type<void> {
  static constexpr auto name = "void";
};

template <>
struct Type<bool> {
  static constexpr auto name = "bool";
};

template <>
struct Type<int> {
  static constexpr auto name = "int";
};

template <>
struct Type<unsigned> {
  static constexpr auto name = "uint";
};

template <>
struct Type<float> {
  static constexpr auto name = "float";
};

template <>
struct Type<double> {
  static constexpr auto name = "double";
};

template <>
struct Type<std::string> {
  static constexpr auto name = "string";
};

template <class T>
struct Type<const T&> {
  static inline const std::string name = "const " + std::string(Type<T>::name) + " &in";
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
    ((params += (params.empty() ? "" : ", ") + std::string(Type<Args>::name)), ...);
    return std::string(Type<R>::name) + " " + name + "(" + params + ")";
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
