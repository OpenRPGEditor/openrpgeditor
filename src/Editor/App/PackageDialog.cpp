#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/App/PackageDialog.hpp"
#include <array>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "glacier/core/Translation.hpp"

#include <charconv>

#if ORE_COMPILE_LAYOUTS
#include "Editor/App/PackageGeneral.ui.hpp"
#include "Editor/App/PackageRuntime.ui.hpp"
#include "Editor/App/PackageWindow.ui.hpp"
#endif

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
enum class Kind {
  Text,
  Number,
  Toggle
};

struct Field {
  int page;
  const char* key;
  Kind kind = Kind::Text;
  const char* fallback = "";
};

constexpr Field FIELDS[]{{0, "name"},
                         {0, "version"},
                         {0, "description"},
                         {0, "main"},
                         {0, "title"},
                         {0, "icon"},
                         {1, "width", Kind::Number},
                         {1, "height", Kind::Number},
                         {1, "min_width", Kind::Number},
                         {1, "min_height", Kind::Number},
                         {1, "position"},
                         {1, "resizable", Kind::Toggle, "true"},
                         {1, "frame", Kind::Toggle, "true"},
                         {1, "fullscreen", Kind::Toggle, "false"},
                         {1, "always_on_top", Kind::Toggle, "false"},
                         {1, "toolbar", Kind::Toggle, "false"},
                         {2, "chromium-args"},
                         {2, "js-flags"},
                         {2, "nodejs", Kind::Toggle, "true"}};

bool windowKey(const Field& field) {
  return field.page == 1 || std::string_view(field.key) == "title" || std::string_view(field.key) == "icon";
}

std::string display(const Json& draft, const Field& field) {
  if (windowKey(field) && !draft.contains("window")) {
    return field.fallback;
  }

  const auto& object = windowKey(field) ? draft.at("window") : draft;
  const auto it = object.find(field.key);
  if (it == object.end()) {
    return field.fallback;
  }

  return it->is_string() ? it->get<std::string>() : it->dump();
}
} // namespace

PackageDialog::PackageDialog()
: glacier::Dialog(glacier::tr("Package Settings")) {
  setOpen(false);
  m_tabs = emplaceChild<glacier::TabWidget>();
  m_status = emplaceChild<glacier::Label>();
  m_json.setLanguage({.name = "JSON", .quotes = "\"", .keywords = {"true", "false", "null"}});
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  m_ready = std::get<0>(m_forms).load(glacier::generated::PACKAGE_GENERAL, diagnostics) && std::get<1>(m_forms).load(glacier::generated::PACKAGE_WINDOW, diagnostics) &&
            std::get<2>(m_forms).load(glacier::generated::PACKAGE_RUNTIME, diagnostics);
#else
  m_ready = true;
  for (int i = 0; i < 3; ++i) {
    const auto bytes = glacier::Resource::read(std::array{":/assets/layouts/PackageGeneral.json", ":/assets/layouts/PackageWindow.json", ":/assets/layouts/PackageRuntime.json"}.at(i));
    if (!bytes || !m_forms[i].load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
      m_ready = false;
    }
  }
#endif
#if ORE_LIVE_LAYOUTS
  for (size_t i = 0; i < m_forms.size(); ++i) {
    LiveLayouts::track(m_forms[i], std::array{"PackageGeneral", "PackageWindow", "PackageRuntime"}[i]);
  }
#endif
  // Labels and toggles are translated by JsonLayout. Placeholders are separate.
  std::vector<std::pair<glacier::LineEdit*, std::string>> placeholders;
  const auto collectPlaceholders = [&](auto&& visit, glacier::Object& parent) -> void {
    for (const auto& child : parent.children()) {
      if (auto* input = dynamic_cast<glacier::LineEdit*>(child.get()); input && !input->placeholderText().empty()) {
        placeholders.emplace_back(input, input->placeholderText());
      }

      visit(visit, *child);
    }
  };

  for (auto& form : m_forms) {
    collectPlaceholders(collectPlaceholders, form);
    m_tabs->addTab(&form, {});
  }

  m_tabs->addTab(&m_json, {});
  for (auto& button : m_buttons) {
    button = emplaceChild<glacier::PushButton>();
  }

  auto retranslate = [this, placeholders = std::move(placeholders)] {
    setTitle(glacier::tr("Package Settings"));
    m_tabs->setTabText(0, glacier::tr("General"));
    m_tabs->setTabText(1, glacier::tr("Window"));
    m_tabs->setTabText(2, glacier::tr("Runtime"));
    m_tabs->setTabText(3, glacier::tr("JSON"));
    m_buttons[0]->setText(glacier::tr("Save"));
    m_buttons[1]->setText(glacier::tr("Cancel"));
    m_buttons[2]->setText(glacier::tr("Apply"));
    for (const auto& [input, source] : placeholders) {
      input->setPlaceholderText(glacier::tr(source));
    }
  };

  retranslate();
  m_translationChange = glacier::translations().changed.connectScoped(std::move(retranslate));
  m_buttons[0]->clicked.connect([this] {
    save(true);
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  m_buttons[2]->clicked.connect([this] {
    save(false);
  });
}

bool PackageDialog::open(const std::filesystem::path& project, int page) {
  if (!m_ready || !m_model.open(project / "package.json") || !m_model.exists()) {
    return false;
  }

  for (auto* button : m_buttons) {
    button->setPressed(false);
  }

  m_draft = m_model.document();
  m_savedJson = m_draft.dump(2);
  m_tabs->setCurrentIndex(page);
  populate();
  m_status->setText("package.json");
  setOpen(true);
  return true;
}

void PackageDialog::populate() {
  for (const auto& field : FIELDS) {
    m_forms[field.page].setValue(field.key, display(m_draft, field));
  }

  m_json.setText(m_draft.dump(2));
  // JSON-only keys remain editable when the structured tabs are visible.
  const auto extras = [](Json document) {
    for (const auto& field : FIELDS) {
      if (windowKey(field)) {
        if (document.contains("window")) {
          document["window"].erase(field.key);
        }
      } else {
        document.erase(field.key);
      }
    }

    return document;
  };

  m_extraChanges = m_draft != m_model.document() && extras(m_draft) != extras(m_model.document());
}

bool PackageDialog::collect() {
  if (m_tabs->currentIndex() == 3) {
    const auto text = m_json.text();
    auto next = Json::parse(text.begin(), text.end(), nullptr, false);
    if (next.is_discarded() || !next.is_object()) {
      m_status->setText(glacier::tr("Enter a valid JSON object."));
      return false;
    }

    if (!m_model.validate(next)) {
      m_status->setText(glacier::tr(m_model.error()));
      return false;
    }

    m_draft = std::move(next);
    return true;
  }

  auto next = m_draft;
  for (const auto& field : FIELDS) {
    const auto value = m_forms[field.page].value(field.key);
    if (value == display(m_draft, field)) {
      continue;
    }

    auto& target = windowKey(field) ? next["window"] : next;
    if (value.empty() && std::string_view(field.key) != "name" && std::string_view(field.key) != "main") {
      target.erase(field.key);
    } else if (field.kind == Kind::Number) {
      int number{};
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
      if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || number <= 0) {
        m_status->setText(glacier::trFormat("{} must be a positive integer.", field.key));
        return false;
      }

      target[field.key] = number;
    } else if (field.kind == Kind::Toggle) {
      target[field.key] = value == "true";
    } else {
      target[field.key] = value;
    }
  }

  m_draft = std::move(next);
  return true;
}

void PackageDialog::switchPage(int page) {
  if (page == m_tabs->currentIndex() || !collect()) {
    return;
  }

  m_tabs->setCurrentIndex(page);
  populate();
  m_status->setText("package.json");
}

void PackageDialog::save(bool close) {
  if (!collect()) {
    return;
  }

  if (!m_model.save(m_draft)) {
    m_status->setText(glacier::tr(m_model.error()));
    return;
  }

  m_savedJson = m_draft.dump(2);
  if (close) {
    accept();
  } else {
    populate();
    m_status->setText(glacier::tr("Saved package.json"));
  }
}

void PackageDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    return;
  }

  const glacier::Vec2 pos{event.x, event.y};
  for (auto* button : m_buttons) {
    if (handleButton(*button, event)) {
      return;
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    if (const int page = m_tabs->tabAt(pos); page >= 0) {
      switchPage(page);
      return;
    }
  }

  const int page = m_tabs->currentIndex();
  if (page == 3) {
    m_json.handleEvent(event);
  } else {
    m_forms[page].handleEvent(event);
  }
}

bool PackageDialog::modified() const {
  if (m_tabs->currentIndex() == 3) {
    return m_json.text() != m_savedJson;
  }

  if (m_extraChanges) {
    return true;
  }

  for (const auto& field : FIELDS) {
    if (m_forms[field.page].value(field.key) != display(m_model.document(), field)) {
      return true;
    }
  }

  return false;
}

void PackageDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  const auto& metrics = renderer.window().displayMetrics();
  const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
  layoutIn(viewport, {680, 442});
  const auto area = contentsRect().inset(glacier::Margins::uniform(12));
  m_tabs->setGeometry({area.x, area.y, area.width, area.height - 72});
  m_status->setGeometry({area.x, area.bottom() - 68, area.width, 28});
  m_footer.layout({area.x, area.bottom() - 34, area.width, 34}, m_buttons);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, modified());
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
