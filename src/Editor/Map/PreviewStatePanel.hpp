#ifndef ORE_EDITOR_MAP_PREVIEW_STATE_PANEL_HPP
#define ORE_EDITOR_MAP_PREVIEW_STATE_PANEL_HPP

#include "Editor/Debug/DebugForm.hpp"
#include "Editor/Map/PreviewStateController.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Map/PreviewStatePanel.ui.hpp"
#endif
#include "Editor/Project/Project.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include <cstddef>
#include <string>

namespace editor {
class PreviewStatePanel final : public glacier::Widget {
  using Kind = PreviewStateController::Kind;
  using Input = glacier::render::InputEventType;

public:
  explicit PreviewStatePanel(MapState& map)
  : m_controller(map)
  , m_form(*this) {
#if ORE_COMPILE_LAYOUTS
    m_form.load(glacier::generated::PREVIEW_STATE_PANEL);
#else
    m_form.load(":/assets/layouts/PreviewStatePanel.json");
#endif
    bindControls();
    m_tabs->currentChanged.connect([this](int) {
      rebuild();
    });
    m_filter->textChanged.connect([this](auto) {
      rebuild();
    });
    m_tree->selectionChanged.connect([this](int) {
      select();
    });
    m_apply->clicked.connect([this] {
      commit();
    });
    m_value->textChanged.connect([this](auto) {
      m_apply->setEnabled(selectedId() != 0 && (switches() || PreviewStateController::number(m_value->text()).has_value()));
    });
  }

  void setGeometry(const glacier::Rect& area) override {
    Widget::setGeometry(area);
    m_form.setGeometry(contentsRect());
  }

  void sync() {
    if (m_controller.sync()) {
      // A release from the old preview must not commit against a new map.
      m_form.handleEvent({.type = Input::FocusLost});
      rebuild();
    }
  }

  bool handleEvent(const glacier::render::InputEvent& event) {
    const glacier::Vec2 point{.x = event.x, .y = event.y};
    const bool click = event.type == Input::MouseDown && event.button == 1;

    if (click && m_tabs->geometry().contains(point)) {
      glacier::FocusChain(*this).handleEvent(event);
      return m_tabs->handleEvent(event);
    }

    const bool trackTabs = event.type == Input::MouseLeave || event.type == Input::FocusLost || event.type == Input::MouseMove || event.type == Input::MouseWheel;

    if (trackTabs && m_tabs->handleEvent(event)) {
      return true;
    }

    if (m_value->isFocused() && event.type == Input::KeyEnter) {
      commit();
      return true;
    }

    const bool activate = m_tree->isFocused() && (event.type == Input::KeyEnter || event.type == Input::KeySpace);
    const bool handled = m_form.handleEvent(event);

    if (activate || (click && handled && event.clicks == 2 && m_tree->rowAt(point) >= 0)) {
      if (switches()) {
        commit();
      } else if (selectedId() != 0) {
        m_tree->setFocused(false);
        m_value->setFocused(true);
        m_value->selectAll();
      }

      return true;
    }

    return handled;
  }

private:
  void bindControls() {
    m_tabs = m_form.get<glacier::TabWidget>("categories");
    m_tabs->addTab(glacier::tr("Switches"));
    m_tabs->addTab(glacier::tr("Variables"));
    m_filter = m_form.get<glacier::LineEdit>("filter");
    m_filter->setPlaceholderText(glacier::tr("Filter by ID or name"));
    m_tree = m_form.get<glacier::TreeView>("entries");
    m_tree->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Value")});
    m_tree->setFirstColumnWidth(86);
    m_tree->setColumnWidth(2, 120);
    m_tree->setSizePolicy(glacier::SizePolicy::ignored());
    m_value = m_form.get<glacier::LineEdit>("variable");
    m_apply = m_form.get<glacier::PushButton>("apply");
  }

  [[nodiscard]] bool switches() const {
    return m_tabs->currentIndex() == 0;
  }

  [[nodiscard]] Kind kind() const {
    return switches() ? Kind::Switch : Kind::Variable;
  }

  [[nodiscard]] std::size_t selectedId() const {
    return m_controller.idAt(m_tree->selectedRow());
  }

  void select() {
    const auto id = selectedId();
    m_value->setVisible(!switches());
    m_value->setEnabled(id != 0);
    m_apply->setText(switches() ? glacier::tr("Toggle switch") : glacier::tr("Set variable"));
    m_value->setText(id != 0 && !switches() ? std::to_string(m_controller.entry(id).value) : std::string{});
    m_apply->setEnabled(id != 0);
  }

  void rebuild(std::size_t selected = 0) {
    const auto top = selected != 0 ? m_tree->firstVisibleRow() : 0;
    m_tree->clear();
    m_controller.filter(kind(), m_filter->text());
    int row = 0;
    for (const auto id : m_controller.ids()) {
      if (id == selected) {
        row = m_tree->rowCount();
      }

      const auto& entry = m_controller.entry(id);
      auto& node = m_tree->addRootItem(PreviewStateController::label(id));
      if (switches()) {
        node.columns = {entry.name, entry.value != 0 ? glacier::tr("ON") : glacier::tr("OFF")};
      } else {
        node.columns = {entry.name, std::to_string(entry.value)};
      }
    }

    if (!m_controller.ids().empty()) {
      m_tree->setSelectedRow(row);
      m_tree->scrollToRow(top);
      m_tree->scrollToRow(row);
    }

    select();
  }

  void commit() {
    const auto id = selectedId();
    if (m_apply->isEnabled() && m_controller.apply(m_tree->selectedRow(), m_value->text())) {
      rebuild(id);
    }
  }

  PreviewStateController m_controller;
  debug::DebugForm m_form;
  glacier::TabWidget* m_tabs{};
  glacier::LineEdit* m_filter{};
  glacier::TreeView* m_tree{};
  glacier::LineEdit* m_value{};
  glacier::PushButton* m_apply{};
};
} // namespace editor

#endif
