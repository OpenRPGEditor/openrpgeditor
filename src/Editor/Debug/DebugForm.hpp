#pragma once
#include "glacier/Glacier.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include <functional>

namespace editor::debug {
// The map and inspector have adaptive panes. Their outer layout responds to pane
// visibility and window width, while nested rows keep the form's own layouts.
class PaneLayout final : public glacier::Layout {
public:
  using Arrange = std::function<void(const glacier::Rect&)>;

  PaneLayout(glacier::Widget* owner, Arrange arrange)
  : Layout(owner)
  , m_arrange(std::move(arrange)) {}

  void addWidget(glacier::Widget*) override {}

  glacier::Size sizeHint() const override {
    return {};
  }

  void setGeometry(const glacier::Rect& bounds) override {
    m_arrange(bounds);
    markClean();
  }

private:
  Arrange m_arrange;
};

class DebugForm {
public:
  explicit DebugForm(glacier::Widget& owner)
  : m_view(owner.emplaceChild<glacier::JsonLayout>()) {
    factory().registerType<glacier::TableView>("TableView");
    factory().registerType<glacier::TreeView>("TreeView");
    factory().registerType<glacier::TabWidget>("TabWidget");
    factory().registerType<glacier::DoubleSpinBox>("DoubleSpinBox");
  }

  glacier::WidgetFactory& factory() {
    return m_view->factory();
  }
#if ORE_COMPILE_LAYOUTS
  void load(const glacier::LayoutDefinition& form) {
    glacier::DiagnosticBag diagnostics;
    if (!m_view->load(form, diagnostics)) {
      fail();
    }
  }
#else
  void load(std::string_view path) {
    glacier::DiagnosticBag diagnostics;
    const auto bytes = glacier::Resource::read(path);
    if (!bytes || !m_view->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
      diagnostics.error("{}", glacier::trFormat("Could not load debugger form {}", path));
      fail();
    }
  }
#endif

  template <typename T>
  T* get(std::string_view id) {
    if (!m_error) {
      if (auto* control = dynamic_cast<T*>(m_view->widget(id))) {
        return control;
      }

      glacier::DiagnosticBag diagnostics;
      diagnostics.error("{}", glacier::trFormat("Missing or invalid debugger control {}", id));
      fail();
    }

    // Keep bindings safe when an external form is incomplete. Only the error
    // label is visible and no substitute controls participate in input.
    return m_view->emplaceChild<T>();
  }

  bool handleEvent(const glacier::render::InputEvent& event) {
    return m_error == nullptr && m_view->handleEvent(event);
  }

  void arrange(PaneLayout::Arrange arrange) {
    if (!m_error) {
      m_view->rootWidget()->setLayout<PaneLayout>(std::move(arrange));
    }
  }

  void setGeometry(const glacier::Rect& bounds) {
    if (m_error) {
      m_error->setGeometry(bounds);
    } else {
      m_view->setGeometry(bounds);
    }
  }

private:
  void fail() {
    m_view->setVisible(false);
    m_view->setEnabled(false);
    m_error = m_view->parentWidget()->emplaceChild<glacier::Label>(glacier::tr("Debugger form unavailable."));
  }

  glacier::JsonLayout* m_view;
  glacier::Label* m_error{};
};
} // namespace editor::debug
