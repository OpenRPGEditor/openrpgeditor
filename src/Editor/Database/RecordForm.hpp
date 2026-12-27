#pragma once

#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/RecordSelection.hpp" // IWYU pragma: export
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <filesystem>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

namespace editor::record {
struct Form {
  glacier::JsonLayout* layout;

  explicit Form(glacier::Widget& owner)
  : layout(owner.emplaceChild<glacier::JsonLayout>()) {
    layout->factory().registerType<EllipsisButton>("EllipsisButton");
    layout->setVisible(false);
  }

  bool load([[maybe_unused]] std::string_view name, [[maybe_unused]] const glacier::LayoutDefinition* definition) {
    glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
    if (!layout->load(*definition, diagnostics)) {
      return false;
    }
#else
    const auto bytes = glacier::Resource::read(std::format(":/assets/layouts/{}.json", name));
    if (!bytes || !layout->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
      return false;
    }
#endif
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*layout, name);
#endif
    return true;
  }

  template <class T>
  T* get(std::string_view key) const {
    return dynamic_cast<T*>(layout->widget(key));
  }

  glacier::PushButton* button(std::string_view id) const {
    return get<glacier::PushButton>(id);
  }

  glacier::SpinBox* spin(std::string_view id) const {
    return get<glacier::SpinBox>(id);
  }

  glacier::TableView* table(std::string_view id) const {
    return get<glacier::TableView>(id);
  }

  glacier::LineEdit* edit(std::string_view id) const {
    return get<glacier::LineEdit>(id);
  }

  bool handle(const glacier::render::InputEvent& e, glacier::Vec2 p) {
    using enum glacier::render::InputEventType;
    for (auto* item : glacier::FocusChain(*layout).tabStops()) {
      if (auto* spinBox = dynamic_cast<glacier::SpinBox*>(item); spinBox && e.type == MouseWheel && spinBox->handleWheel(e.y, p)) {
        return true;
      }

      if (auto* textBox = dynamic_cast<glacier::TextEdit*>(item); textBox != nullptr && textBox->isFocused() && textBox->handleEvent(e)) {
        return true;
      }
    }

    return layout->handleEvent(e);
  }

  bool tableInput(glacier::TableView& table, const glacier::render::InputEvent& event, glacier::Vec2 point) {
    return tableInput(table, event, point, [&] {
      return table.handleClick(point, event.clicks);
    });
  }

  bool tableInput(glacier::TableView& table, const glacier::render::InputEvent& event, glacier::Vec2 point, const auto& click) {
    using enum glacier::render::InputEventType;
    if (table.handleScrollBarEvent(event)) {
      return true;
    }

    if (event.type == MouseMove) {
      table.handleMouseMove(point);
    }

    if (event.type == MouseWheel && table.handleWheel(event.y, point)) {
      return true;
    }

    if (event.type == MouseDown && event.button == 1 && table.geometry().contains(point)) {
      for (auto* widget : glacier::FocusChain(*layout).tabStops()) {
        widget->setFocused(widget == &table);
      }

      return click();
    }

    if (table.isFocused() && (event.type == KeyDown || event.type == KeyUp)) {
      const int next = table.selectedRow() + (event.type == KeyDown ? 1 : -1);
      if (next >= 0 && next < table.rowCount()) {
        table.setSelectedRow(next);
      }

      return true;
    }

    return false;
  }
};

} // namespace editor::record
