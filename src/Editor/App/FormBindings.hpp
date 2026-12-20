#pragma once

#include "glacier/Glacier.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

namespace editor {
// Validate the whole form before attaching callbacks to any of its controls.
class FormBindings {
public:
  FormBindings(glacier::JsonLayout& form, std::string_view name)
  : m_form(form)
  , m_name(name) {}

  template <const glacier::LayoutDefinition& Definition>
  [[nodiscard]] bool load() {
#if ORE_COMPILE_LAYOUTS
    m_valid = m_form.load(Definition, m_diagnostics);
#else
    const auto bytes = glacier::Resource::read(std::format(":/assets/layouts/{}.json", m_name));
    m_valid = bytes && m_form.load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), m_diagnostics);
#endif
    if (!m_valid) {
      m_diagnostics.error("{}", glacier::trFormat("Could not load the {} form.", m_name));
      return false;
    }
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(m_form, m_name);
#endif
    return true;
  }

  template <typename T>
  void bind(T*& target, std::string_view name) {
    target = dynamic_cast<T*>(m_form.widget(name));
    if (!target) {
      m_diagnostics.error("{}", glacier::trFormat("Missing or incompatible control '{}' in {}.", name, m_name));
      m_valid = false;
    }
  }

  [[nodiscard]] bool valid() const {
    return m_valid;
  }

private:
  glacier::JsonLayout& m_form;
  std::string m_name;
  glacier::DiagnosticBag m_diagnostics;
  bool m_valid{};
};
} // namespace editor
