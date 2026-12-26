#include "Editor/App/PackageDialog.hpp"
#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/PackageFrame.ui.hpp"
#include "Editor/App/PackageGeneral.ui.hpp"
#include "Editor/App/PackageRuntime.ui.hpp"
#include "Editor/App/PackageWindow.ui.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
enum class Kind {
  Text,
  Number,
  Toggle,
};

struct Field {
  std::size_t page;
  const char* key;
  Kind kind = Kind::Text;
  const char* fallback = "";
};

constexpr std::array FIELDS{
    Field{.page = 0, .key = "name"},
    Field{.page = 0, .key = "version"},
    Field{.page = 0, .key = "description"},
    Field{.page = 0, .key = "main"},
    Field{.page = 0, .key = "title"},
    Field{.page = 0, .key = "icon"},
    Field{.page = 1, .key = "width", .kind = Kind::Number},
    Field{.page = 1, .key = "height", .kind = Kind::Number},
    Field{.page = 1, .key = "min_width", .kind = Kind::Number},
    Field{.page = 1, .key = "min_height", .kind = Kind::Number},
    Field{.page = 1, .key = "position"},
    Field{.page = 1, .key = "resizable", .kind = Kind::Toggle, .fallback = "true"},
    Field{.page = 1, .key = "frame", .kind = Kind::Toggle, .fallback = "true"},
    Field{.page = 1, .key = "fullscreen", .kind = Kind::Toggle, .fallback = "false"},
    Field{.page = 1, .key = "always_on_top", .kind = Kind::Toggle, .fallback = "false"},
    Field{.page = 1, .key = "toolbar", .kind = Kind::Toggle, .fallback = "false"},
    Field{.page = 2, .key = "chromium-args"},
    Field{.page = 2, .key = "js-flags"},
    Field{.page = 2, .key = "nodejs", .kind = Kind::Toggle, .fallback = "true"},
};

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
: glacier::Dialog(glacier::tr("Package Settings"))
, m_frame(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings frame(*m_frame, "PackageFrame");
  if (!frame.load<glacier::generated::PACKAGE_FRAME>()) {
    return;
  }

  frame.bind(m_tabs, "tabs");
  frame.bind(m_status, "status");
  frame.bind(m_buttonRow, "footer");
  auto& [saveButton, cancelButton, applyButton] = m_buttons;
  frame.bind(saveButton, "save");
  frame.bind(cancelButton, "cancel");
  frame.bind(applyButton, "apply");
  if (!frame.valid()) {
    return;
  }

  m_json.setLanguage({.name = "JSON", .quotes = "\"", .keywords = {"true", "false", "null"}});
  FormBindings general(m_forms.at(0), "PackageGeneral");
  FormBindings window(m_forms.at(1), "PackageWindow");
  FormBindings runtime(m_forms.at(2), "PackageRuntime");
  if (!general.load<glacier::generated::PACKAGE_GENERAL>() || !window.load<glacier::generated::PACKAGE_WINDOW>() || !runtime.load<glacier::generated::PACKAGE_RUNTIME>()) {
    return;
  }

  // A missing input in an external form must never look like a request to
  // erase an optional manifest key during the next tab change or save.
  const std::array pages{&general, &window, &runtime};
  std::vector<std::pair<glacier::LineEdit*, std::string>> placeholders;
  for (const auto& field : FIELDS) {
    auto& page = *pages.at(field.page);
    if (field.kind == Kind::Toggle) {
      glacier::CheckBox* toggle{};
      page.bind(toggle, field.key);
    } else {
      glacier::LineEdit* input{};
      page.bind(input, field.key);
      if (input != nullptr && !input->placeholderText().empty()) {
        placeholders.emplace_back(input, input->placeholderText());
      }
    }
  }

  if (!general.valid() || !window.valid() || !runtime.valid()) {
    return;
  }

  for (auto& form : m_forms) {
    m_tabs->addTab(&form, {});
  }

  m_tabs->addTab(&m_json, {});

  auto retranslate = [this, placeholders = std::move(placeholders)] {
    setTitle(glacier::tr("Package Settings"));
    m_tabs->setTabText(0, glacier::tr("General"));
    m_tabs->setTabText(1, glacier::tr("Window"));
    m_tabs->setTabText(2, glacier::tr("Runtime"));
    m_tabs->setTabText(3, glacier::tr("JSON"));
    for (const auto& [input, source] : placeholders) {
      input->setPlaceholderText(glacier::tr(source));
    }
  };

  retranslate();
  m_translationChange = glacier::translations().changed.connectScoped(std::move(retranslate));
  saveButton->clicked.connect([this] {
    save(true);
  });

  cancelButton->clicked.connect([this] {
    reject();
  });

  applyButton->clicked.connect([this] {
    save(false);
  });

  m_ready = true;
}

bool PackageDialog::open(const std::filesystem::path& project, int page) {
  if (!m_ready || !m_model.open(project / "package.json") || !m_model.exists()) {
    return false;
  }

  m_footer.refresh();
  for (auto* button : m_buttons) {
    button->setHovered(false);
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
    m_forms.at(field.page).setValue(field.key, display(m_draft, field));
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
    const auto value = m_forms.at(field.page).value(field.key);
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
  if (!isOpen()) {
    return;
  }

  using enum glacier::render::InputEventType;
  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (handleMove(event, viewport)) {
    return;
  }

  const glacier::Vec2 pos{.x = event.x, .y = event.y};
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
    m_forms.at(static_cast<std::size_t>(page)).handleEvent(event);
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
    if (m_forms.at(field.page).value(field.key) != display(m_model.document(), field)) {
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
  const glacier::Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  layoutIn(viewport, {.width = 680, .height = 442});
  m_frame->setGeometry(contentsRect().inset(glacier::Margins::uniform(12)));
  m_footer.layout(m_buttonRow->geometry(), m_buttons);
  // The tab pages are owned by this dialog outside the frame's widget tree.
  if (auto* page = m_tabs->page(m_tabs->currentIndex())) {
    page->setLayoutDirection(m_tabs->layoutDirection());
  }

  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  setModifiedTitle(*this, modified());
  glacier::Dialog::render(renderer, theme);
}
} // namespace editor
