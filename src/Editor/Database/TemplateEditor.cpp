#include "Editor/Database/TemplateEditor.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ProjectTemplates.ui.hpp"
#endif
#include <algorithm>
#include <cctype>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
constexpr std::array CHANNELS{"red", "green", "blue", "fourth"};
const record::Json EMPTY;

std::string fold(std::string value) {
  for (auto& c : value) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }

  return value;
}
} // namespace

TemplateEditor::TemplateEditor(DatabasePages& pages)
: m_record{pages, 16, {}}
, m_form(*this) {
  m_form.layout->factory().registerType<CommandView>("CommandView", "Database", "TableView");
#if ORE_COMPILE_LAYOUTS
  if (!m_form.load("ProjectTemplates", &glacier::generated::PROJECT_TEMPLATES)) {
    return;
  }
#else
  if (!m_form.load("ProjectTemplates", nullptr)) {
    return;
  }
#endif
  m_form.layout->setVisible(true);
  auto* view = m_form.get<CommandView>("commands");
  if (!view) {
    return;
  }

  m_commands = std::make_unique<record::RecordCommands>(m_record, m_form, *view, commandRequested);
  m_form.get<glacier::ComboBox>("templates")->currentIndexChanged.connect([this](int row) {
    if (m_sync || row < 0 || size_t(row) >= m_rows.size()) {
      return;
    }

    m_index = m_rows[row];
    m_page = 0;
    show();
  });

  m_form.get<glacier::ComboBox>("type")->currentIndexChanged.connect([this](int type) {
    if (!m_sync) {
      changeType(type);
    }
  });

  m_form.get<glacier::ComboBox>("page")->currentIndexChanged.connect([this](int page) {
    if (!m_sync && page >= 0) {
      m_page = page;
      showPage();
    }
  });

  m_form.edit("name")->textChanged.connect([this](std::string_view value) {
    if (m_sync || !m_record.set("name", std::string(value))) {
      return;
    }

    auto* combo = m_form.get<glacier::ComboBox>("templates");
    auto labels = combo->items();
    int row = combo->currentIndex();
    if (row < 0 || size_t(row) >= labels.size()) {
      return;
    }

    labels[row] = value;
    m_sync = true;
    combo->setItems(std::move(labels));
    combo->setCurrentIndex(row);
    m_sync = false;
  });

  m_form.get<glacier::ScriptEditor>("note")->textChanged.connect([this](std::string_view value) {
    if (!m_sync) {
      static_cast<void>(m_record.set("note", std::string(value)));
    }
  });

  m_form.button("add")->clicked.connect([this] {
    change(true);
  });

  m_form.button("remove")->clicked.connect([this] {
    change(false);
  });

  for (int i = 0; i < 4; ++i) {
    m_form.spin(CHANNELS[i])->valueChanged.connect([this, i](int value) {
      if (!m_sync) {
        setColor(i, value);
      }
    });
  }

  visibilityChanged.connect([this](bool visible) {
    if (!visible) {
      closePopup();
    }
  });
}

void TemplateEditor::filter(std::string_view query, bool byName) {
  m_filter = fold(std::string(query));
  m_byName = byName;
}

void TemplateEditor::refresh() {
  if (!m_commands || m_record.pages.category() != 16) {
    return;
  }

  auto& records = record::field(m_record.pages.document(), "templates");
  m_rows.clear();
  std::vector<std::string> labels;
  for (size_t i = 0; i < records.size(); ++i) {
    const auto& record = records[i];
    auto name = record::text(record, "name");
    auto match = m_byName ? name : std::format("{} {}", record::integer(record, "id"), name);
    if (!m_filter.empty() && !fold(std::move(match)).contains(m_filter)) {
      continue;
    }

    m_rows.push_back(int(i));
    labels.push_back(name);
  }

  auto found = std::ranges::find(m_rows, m_index);
  if (found == m_rows.end()) {
    m_index = m_rows.empty() ? -1 : m_rows.front();
    m_page = 0;
  }

  int row = m_rows.empty() ? -1 : found == m_rows.end() ? 0 : int(found - m_rows.begin());
  m_sync = true;
  auto* list = m_form.get<glacier::ComboBox>("templates");
  list->setItems(std::move(labels));
  list->setCurrentIndex(row);
  list->setEnabled(row >= 0);
  m_sync = false;
  show();
}

void TemplateEditor::change(bool add) {
  if (m_record.pages.category() != 16) {
    return;
  }

  auto records = record::field(m_record.pages.document(), "templates");
  if (!records.is_array()) {
    return;
  }

  int next = m_index;
  if (add) {
    next = int(records.size());
    records.push_back({{"id", next + 1}, {"name", glacier::tr("New template")}, {"note", ""}, {"type", 0}, {"commands", ""}, {"parameters", record::Json::array()}});
  } else {
    if (next < 0 || size_t(next) >= records.size()) {
      return;
    }

    records.erase(records.begin() + next);
    for (int i = next; i < int(records.size()); ++i) {
      records[i]["id"] = i + 1;
    }

    next = glacier::util::min(next, int(records.size()) - 1);
  }

  if (m_record.pages.set("/templates", std::move(records))) {
    m_index = next;
    m_page = 0;
    refresh();
  }
}

void TemplateEditor::changeType(int index) {
  if (index < 0 || index > 2 || record::integer(m_record.value(), "type") == 2) {
    return;
  }

  int type = index == 2 ? 3 : index;
  auto item = m_record.value();
  if (!item.is_object() || record::integer(item, "type") == type) {
    return;
  }

  item["type"] = type;
  if (type && record::field(item, "parameters").empty()) {
    item["parameters"] = record::Json::array({0, 0, 0, 0});
  }

  if (m_record.pages.set(m_record.path, std::move(item))) {
    show();
  }
}

void TemplateEditor::setColor(int channel, int value) {
  auto params = record::field(m_record.value(), "parameters");
  if (params.is_null()) {
    params = record::Json::array();
  }

  if (!params.is_array()) {
    return;
  }

  while (params.size() < 4) {
    params.push_back(0);
  }

  params[channel] = value;
  static_cast<void>(m_record.set("parameters", std::move(params)));
}

void TemplateEditor::show() {
  m_sync = true;
  m_list = nullptr;
  m_record.path = m_index < 0 ? "" : std::format("/templates/{}", m_index);
  const auto& item = m_record.value();
  const bool valid = item.is_object();
  int type = record::integer(item, "type");
  bool event = type == 2;
  bool color = type == 1 || type == 3;
  for (auto id : {"properties", "notes"}) {
    m_form.layout->widget(id)->setVisible(valid);
  }

  m_form.button("remove")->setEnabled(valid);
  m_form.layout->widget("contents")->setVisible(valid && !color);
  m_form.layout->widget("tone")->setVisible(valid && color);
  m_form.layout->widget("spacer")->setVisible(!valid || color);
  if (valid) {
    m_form.edit("name")->setText(record::text(item, "name"));
    m_form.get<glacier::ScriptEditor>("note")->setText(record::text(item, "note"));
    auto* types = m_form.get<glacier::ComboBox>("type");
    types->setItems(event ? std::vector<std::string>{glacier::tr("Event")} : std::vector<std::string>{glacier::tr("Command"), glacier::tr("Tint"), glacier::tr("Flash")});
    types->setEnabled(!event);
    types->setCurrentIndex(event ? 0 : type == 3 ? 2 : type);
    if (color) {
      m_form.get<glacier::Label>("channel")->setText(type == 3 ? glacier::tr("Alpha") : glacier::tr("Gray"));
      for (int i = 0; i < 4; ++i) {
        auto* spin = m_form.spin(CHANNELS[i]);
        spin->setRange(type == 1 && i != 3 ? -255 : 0, 255);
        spin->setValue(record::number(record::at(record::field(item, "parameters"), i)));
      }
    } else {
      auto commands = record::text(item, "commands");
      m_payload = commands.empty() ? record::Json::array() : record::Json::parse(commands, nullptr, false);
      const auto& pages = record::field(m_payload, "pages");
      m_form.layout->widget("pages")->setVisible(event);
      if (event) {
        std::vector<std::string> labels;
        if (pages.is_array()) {
          for (int i = 0; i < int(pages.size()); ++i) {
            labels.push_back(glacier::trFormat("Page {}", i + 1));
          }
        }

        m_page = glacier::util::clamp(m_page, 0, glacier::util::max(0, int(labels.size()) - 1));
        auto* page = m_form.get<glacier::ComboBox>("page");
        page->setItems(std::move(labels));
        page->setCurrentIndex(m_page);
      }

      showPage();
    }
  }

  setGeometry(geometry());
  m_sync = false;
}

void TemplateEditor::showPage() {
  m_list = nullptr;
  if (record::integer(m_record.value(), "type") == 2) {
    auto& pages = record::field(m_payload, "pages");
    if (record::at(pages, m_page).contains("list")) {
      m_list = &m_payload["pages"][m_page]["list"];
    }
  } else {
    m_list = &m_payload;
  }

  if (m_list && (!m_list->is_array() || !std::ranges::all_of(*m_list, [](const record::Json& cmd) {
        return record::field(cmd, "code").is_number_integer() && record::field(cmd, "parameters").is_array();
      }))) {
    m_list = nullptr;
  }

  m_form.table("commands")->setVisible(m_list);
  m_form.layout->widget("invalid")->setVisible(!m_list);
  if (!m_list) {
    return;
  }

  if (m_list->empty()) {
    m_list->push_back({{"code", 0}, {"indent", 0}, {"parameters", record::Json::array()}});
  }

  m_commands->bindEncoded(*m_list, [this](const record::Json& list) {
    return update(m_record.path + "/commands", list);
  });
}

const record::Json& TemplateEditor::commands(std::string_view path) const {
  return m_list && m_record.value().is_object() && path == m_record.path + "/commands" ? *m_list : EMPTY;
}

bool TemplateEditor::update(std::string_view path, const record::Json& list) {
  if (!commands(path).is_array() || !list.is_array()) {
    return false;
  }

  auto original = std::exchange(*m_list, list);
  if (m_record.set("commands", m_payload.dump())) {
    return true;
  }

  *m_list = std::move(original);
  return false;
}

void TemplateEditor::closePopup() {
  if (m_popup) {
    m_popup->hidePopup();
  }

  m_popup = nullptr;
  m_opening = false;
}

void TemplateEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  m_form.layout->setGeometry(rect);
}

bool TemplateEditor::handle(const glacier::render::InputEvent& e, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!m_commands || !isVisible()) {
    return false;
  }

  if (e.type == MouseDown || e.type == MouseUp || e.type == MouseMove) {
    m_pointer = {e.x, e.y};
  }

  if (m_popup && m_popup->isPopupVisible() && m_popup->handlePopupEvent(e)) {
    return true;
  }

  if ((e.type == MouseDown || e.type == MouseWheel) && !viewport.contains(m_pointer)) {
    return false;
  }

  if (e.type == MouseDown || e.type == KeyEnter || e.type == KeySpace) {
    auto stops = glacier::FocusChain(*m_form.layout).tabStops();
    for (auto* w : stops) {
      auto* combo = dynamic_cast<glacier::ComboBox*>(w);
      if (!combo || !combo->isEnabled() || (e.type == MouseDown ? e.button != 1 || !combo->geometry().contains(m_pointer) : !combo->isFocused())) {
        continue;
      }

      for (auto* stop : stops) {
        stop->setFocused(stop == combo);
      }

      m_popup = combo;
      m_opening = true;
      return true;
    }
  }

  if (m_list && m_commands->handle(e, m_pointer)) {
    return true;
  }

  return m_form.handle(e, m_pointer);
}

void TemplateEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible()) {
    return;
  }

  glacier::Widget::render(renderer, theme);
  if (m_popup) {
    if (m_opening) {
      m_popup->showPopup(renderer);
      m_opening = false;
    }

    m_popup->pollPopupEvents();
    m_popup->renderPopup(renderer, theme);
    if (!m_popup->isPopupVisible()) {
      m_popup = nullptr;
    }
  }
}
} // namespace editor
