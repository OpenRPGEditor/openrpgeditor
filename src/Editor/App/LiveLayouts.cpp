#include "Editor/App/LiveLayouts.hpp"
#include "glacier/Glacier.hpp"

#include <map>
#include <nlohmann/json.hpp>

#if ORE_COMPILE_LAYOUTS && GLACIER_DEV_LAYOUTS
#include "LiveFormSources.hpp"
#endif

namespace editor::LiveLayouts {
namespace {
using Json = nlohmann::ordered_json;
using Path = std::filesystem::path;

struct Form {
  glacier::JsonLayout* layout;
  Json definition;
};

std::map<Path, Form> forms;
Path current;
glacier::LayoutEditor* active{};
glacier::ConnectionId subscription{};
glacier::ScopedConnection closing;

std::string definition(std::string_view name) {
#if ORE_COMPILE_LAYOUTS && GLACIER_DEV_LAYOUTS
  return compiledForm(name);
#else
  const auto bytes = glacier::Resource::read(std::format(":/assets/layouts/{}.json", name));
  if (!bytes) {
    return {};
  }

  return {reinterpret_cast<const char*>(bytes->data()), bytes->size()};
#endif
}

// Match the existing child objects, including anonymous labels, without
// traversing any children owned by the custom controls themselves.
template <class Visitor>
bool visit(Json& node, glacier::Widget& widget, Visitor&& visitor) {
  if (node.is_string()) {
    node = Json{{"text", node.get<std::string>()}};
  }

  if (!node.is_object() || (!node.value("id", "").empty() && node.value("id", "") != widget.objectName())) {
    return false;
  }

  if (!visitor(node, widget)) {
    return false;
  }

  if (!node.contains("children")) {
    return true;
  }

  auto it = widget.children().begin();
  for (auto& child : node["children"]) {
    glacier::Widget* item = nullptr;
    while (!item && it != widget.children().end()) {
      item = dynamic_cast<glacier::Widget*>((it++)->get());
    }

    if (!item || !visit(child, *item, visitor)) {
      return false;
    }
  }

  return true;
}

void snapshot(Json& node, glacier::Widget& widget) {
  const auto minimum = widget.minimumSize();
  const auto maximum = widget.maximumSize();
  if (minimum.width == maximum.width) {
    node["width"] = minimum.width;
  }

  if (minimum.height == maximum.height) {
    node["height"] = minimum.height;
  }

  if (auto* layout = widget.layout(); layout && node.contains("children") && (dynamic_cast<glacier::BoxLayout*>(layout) || dynamic_cast<glacier::GridLayout*>(layout))) {
    node["spacing"] = layout->spacing();
    node["padding"] = layout->margins().left;
  }
}

void mirrorValue(const Json& node, glacier::JsonLayout& live, glacier::JsonLayout& preview) {
  const auto id = node.value("id", "");
  if (id.empty()) {
    return;
  }

  auto* field = live.widget(id);
  if (dynamic_cast<glacier::LineEdit*>(field) || dynamic_cast<glacier::CheckBox*>(field) || dynamic_cast<glacier::RadioButton*>(field) || dynamic_cast<glacier::SpinBox*>(field) ||
      dynamic_cast<glacier::Slider*>(field)) {
    preview.setValue(id, live.value(id));
  }
}

using Changes = std::vector<std::function<void()>>;

// Validate all edits first. Changing identity, bindings, control state, or
// hierarchy requires rebuilding the host code that owns those objects.
bool stage(Json before, Json after, glacier::JsonLayout& live, glacier::Widget& widget, glacier::Widget& preview, Changes& changes) {
  before.erase("children");
  after.erase("children");
  const auto changed = [&](const char* key) {
    const auto a = before.find(key), b = after.find(key);
    return a == before.end() ? b != after.end() : b == after.end() || *a != *b;
  };

  if (changed("width") || changed("height")) {
    auto low = widget.minimumSize(), high = widget.maximumSize();
    if (changed("width")) {
      low.width = preview.minimumSize().width;
      high.width = preview.maximumSize().width;
    }

    if (changed("height")) {
      low.height = preview.minimumSize().height;
      high.height = preview.maximumSize().height;
    }

    changes.emplace_back([&widget, low, high] {
      widget.setMinimumSize(low);
      widget.setMaximumSize(high);
    });
  }

  if (changed("x") || changed("y")) {
    if (!live.isCanvas() || widget.parentWidget() != live.rootWidget()) {
      return false;
    }

    const glacier::Vec2 position{after.value("x", 0.f), after.value("y", 0.f)};
    changes.emplace_back([&live, &widget, position] {
      live.setCanvasPosition(widget, position);
    });
  }

  if (changed("spacing") || changed("padding")) {
    auto* layout = widget.layout();
    auto* sample = preview.layout();
    if (!sample || (!dynamic_cast<glacier::BoxLayout*>(layout) && !dynamic_cast<glacier::GridLayout*>(layout))) {
      return false;
    }

    if (changed("spacing")) {
      changes.emplace_back([layout, sample] {
        layout->setSpacing(sample->spacing());
      });
    }

    if (changed("padding")) {
      changes.emplace_back([layout, sample] {
        layout->setMargins(sample->margins());
      });
    }
  }

  if (changed("text")) {
    auto text = after.value("text", "");
    if (after.value("translatable", false)) {
      text = glacier::tr(text);
    }

    if (auto* label = dynamic_cast<glacier::Label*>(&widget)) {
      changes.emplace_back([label, text] {
        label->setText(text);
      });
    } else if (auto* button = dynamic_cast<glacier::AbstractButton*>(&widget)) {
      changes.emplace_back([button, text] {
        button->setText(text);
      });
    } else if (auto* group = dynamic_cast<glacier::GroupBox*>(&widget)) {
      changes.emplace_back([group, text] {
        group->setTitle(text);
      });
    } else {
      return false;
    }
  }

  if (changed("toolTip")) {
    changes.emplace_back([&widget, &preview] {
      widget.setToolTip(std::string(preview.toolTip()));
    });
  }

  if (changed("styleSheet")) {
    changes.emplace_back([&widget, css = after.value("styleSheet", "")] {
      widget.setStyleSheet(css);
    });
  }

  for (auto key : {"width", "height", "x", "y", "spacing", "padding", "text", "toolTip", "styleSheet"}) {
    before.erase(key);
    after.erase(key);
  }

  return nlohmann::json(before) == nlohmann::json(after);
}

Json normalize(std::string_view source) {
  auto root = Json::parse(source, nullptr, false);
  if (root.is_array()) {
    root = Json{{"children", std::move(root)}};
  }

  return root;
}
} // namespace

void track(glacier::JsonLayout& form, std::string_view name) {
  if (!form.rootWidget() || glacier::WidgetFactory::isDesignerPreview()) {
    return;
  }

  auto root = normalize(definition(name));
  if (!root.is_object()) {
    return;
  }

  Path path = std::format("{}.ui.json", name);
  if (forms.contains(path)) {
    path = std::format("{} ({}).ui.json", name, form.objectId());
  }

  forms.emplace(path, Form{&form, std::move(root)});
  if (active) {
    active->preview().factory().importNative(form.factory());
  }

  form.rootWidget()->destroyed.connect([path](glacier::Object*) {
    if (current == path) {
      detach();
    }

    forms.erase(path);
  });
}

std::vector<Path> sources() {
  std::vector<Path> result;
  for (const auto& [path, _] : forms) {
    result.push_back(path);
  }

  return result;
}

void detach() {
  current.clear();
  if (active) {
    active->sourceChanged.disconnect(subscription);
  }

  active = nullptr;
  closing.disconnect();
}

std::string edit(glacier::LayoutEditor& editor, const Path& source, std::function<void(std::string)> rejected) {
  detach();
  auto it = forms.find(source);
  if (it == forms.end()) {
    return glacier::tr("The selected form is no longer open.");
  }

  auto& form = it->second;
  auto& layout = *form.layout;
  auto draft = form.definition;
  if (!visit(draft, *layout.rootWidget(), [](Json& node, glacier::Widget& widget) {
        snapshot(node, widget);
        return true;
      })) {
    return glacier::tr("The running form no longer matches its definition.");
  }

  editor.preview().factory().importNative(layout.factory());
  if (!editor.setSource(draft.dump(2))) {
    return glacier::tr("Cannot preview this running form.");
  }

  form.definition = std::move(draft);
  current = source;
  visit(form.definition, *layout.rootWidget(), [&](Json& node, glacier::Widget&) {
    mirrorValue(node, layout, editor.preview());
    return true;
  });

  active = &editor;
  subscription = editor.sourceChanged.connect([&editor, rejected = std::move(rejected)](std::string_view) {
    if (active != &editor || !editor.isValid()) {
      return;
    }

    auto error = apply(editor);
    if (!error.empty() && rejected) {
      rejected(std::move(error));
    }
  });

  closing = editor.destroyed.connectScoped([](glacier::Object*) {
    active = nullptr;
    detach();
  });

  return {};
}

std::string apply(glacier::LayoutEditor& editor) {
  const auto it = forms.find(current);
  if (it == forms.end() || active != &editor || !editor.isValid()) {
    return glacier::tr("The live form is unavailable or invalid.");
  }

  auto& form = it->second;
  auto& layout = *form.layout;
  auto draft = normalize(editor.source());
  std::vector<std::pair<Json*, glacier::Widget*>> previous;
  if (!visit(form.definition, *layout.rootWidget(), [&](Json& node, glacier::Widget& widget) {
        previous.emplace_back(&node, &widget);
        return true;
      })) {
    return glacier::tr("The running form no longer matches its definition.");
  }

  size_t index = 0;
  Changes changes;
  const bool ok = visit(draft, *editor.preview().rootWidget(), [&](Json& node, glacier::Widget& preview) {
    if (index >= previous.size()) {
      return false;
    }

    auto [before, widget] = previous[index++];
    if (before->contains("children") != node.contains("children") || (before->contains("children") && before->at("children").size() != node["children"].size())) {
      return false;
    }

    return stage(*before, node, layout, *widget, preview, changes);
  });

  if (!ok || index != previous.size()) {
    return glacier::tr("Only presentation changes can be applied to a running form.");
  }

  for (auto& change : changes) {
    change();
  }

  form.definition = std::move(draft);
  layout.setGeometry(layout.geometry());
  visit(form.definition, *layout.rootWidget(), [&](Json& node, glacier::Widget&) {
    mirrorValue(node, layout, editor.preview());
    return true;
  });

  return {};
}
} // namespace editor::LiveLayouts
