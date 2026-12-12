#pragma once

#include <angelscript.h>

#include <utility>

/**
 * A reference to a script object, kept alive for as long as the reference is.
 */
class ScriptObject {
public:
  ScriptObject() = default;
  // Takes over a reference the caller already holds
  static ScriptObject adopt(asIScriptObject* object) {
    ScriptObject ref;
    ref.m_object = object;
    return ref;
  }
  ScriptObject(const ScriptObject& other)
  : m_object(other.m_object) {
    if (m_object) {
      m_object->AddRef();
    }
  }
  ScriptObject(ScriptObject&& other) noexcept
  : m_object(other.m_object) {
    other.m_object = nullptr;
  }
  ScriptObject& operator=(ScriptObject other) noexcept {
    std::swap(m_object, other.m_object);
    return *this;
  }
  ~ScriptObject() {
    if (m_object) {
      m_object->Release();
    }
  }

  [[nodiscard]] asIScriptObject* get() const { return m_object; }
  explicit operator bool() const { return m_object != nullptr; }

private:
  asIScriptObject* m_object{nullptr};
};
