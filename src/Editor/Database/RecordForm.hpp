#pragma once

#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/Glacier.hpp"
#include <filesystem>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

namespace editor::record {
using Json = DatabasePages::Json;

inline const Json& field(const Json& obj, std::string_view key) {
  static const Json empty;
  auto it = obj.find(key);
  return it == obj.end() ? empty : *it;
}

inline const Json& referenceEntries(const Json& target, const std::filesystem::path& file) {
  const auto name = file.filename();
  if (name == rpgm::files::COMMON_EVENTS) {
    return field(target, "list");
  }

  if (name == rpgm::files::SKILLS) {
    return field(target, "effects");
  }

  if (name == rpgm::files::CLASSES || name == rpgm::files::WEAPONS || name == rpgm::files::ARMORS || name == rpgm::files::ENEMIES || name == rpgm::files::STATES) {
    return field(target, "traits");
  }

  static const Json empty;
  return empty;
}

inline const Json& at(const Json& array, size_t index) {
  static const Json empty;
  return array.is_array() && index < array.size() ? array[index] : empty;
}

inline int number(const Json& val, int fallback = 0) {
  return val.is_number_integer() && val >= std::numeric_limits<int>::min() && val <= std::numeric_limits<int>::max() ? val.get<int>() : fallback;
}

inline int integer(const Json& obj, std::string_view key, int fallback = 0) {
  return number(field(obj, key), fallback);
}

inline std::string text(const Json& obj, std::string_view key) {
  const auto& v = field(obj, key);
  return v.is_string() ? v.get<std::string>() : std::string{};
}

inline bool flag(const Json& obj, std::string_view key) {
  return field(obj, key) == true;
}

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

      if (auto* script = dynamic_cast<glacier::ScriptEditor*>(item); script && script->isFocused() && script->handleEvent(e)) {
        return true;
      }
    }

    return layout->handleEvent(e);
  }

  bool tableInput(glacier::TableView& table, const glacier::render::InputEvent& e, glacier::Vec2 p) {
    using enum glacier::render::InputEventType;
    if (table.handleScrollBarEvent(e)) {
      return true;
    }

    if (e.type == MouseMove) {
      table.handleMouseMove(p);
    }

    if (e.type == MouseWheel && table.handleWheel(e.y, p)) {
      return true;
    }

    if (e.type == MouseDown && e.button == 1 && table.geometry().contains(p)) {
      for (auto* widget : glacier::FocusChain(*layout).tabStops()) {
        widget->setFocused(widget == &table);
      }

      return table.handleClick(p, e.clicks);
    }

    if (table.isFocused() && (e.type == KeyDown || e.type == KeyUp)) {
      int next = table.selectedRow() + (e.type == KeyDown ? 1 : -1);
      if (next >= 0 && next < table.rowCount()) {
        table.setSelectedRow(next);
      }

      return true;
    }

    return false;
  }
};

struct Selection {
  DatabasePages& pages;
  int category;
  std::string path;

  const Json& value() const {
    static const Json empty;
    if (path.empty() || pages.category() != category) {
      return empty;
    }

    Json::json_pointer key(path);
    const auto& doc = pages.document();
    return doc.contains(key) ? doc[key] : empty;
  }

  bool set(std::string_view key, Json data) const {
    return value().is_object() && pages.set(std::format("{}/{}", path, key), std::move(data));
  }
};
} // namespace editor::record
