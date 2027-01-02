#include "Editor/Database/TemplateEditor.hpp"
#include "Database/TemplateColor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Database/TemplateController.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ProjectTemplates.ui.hpp"
#endif
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace editor {
using glacier::tr;

namespace {
using Type = TemplateController::Type;
using Color = rpgm::TemplateColor;
constexpr std::array TYPES{Type::Command, Type::Tint, Type::Flash};
constexpr std::array CHANNELS{"red", "green", "blue", "fourth"};

std::string fold(std::string value) {
  for (auto& letter : value) {
    letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  }

  return value;
}
} // namespace

TemplateEditor::TemplateEditor(DatabasePages& pages)
: m_record{.pages = pages, .category = TemplateController::CATEGORY, .path = {}}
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

    m_index = m_rows.at(static_cast<std::size_t>(row));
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
    if (m_sync) {
      return;
    }

    if (!m_controller.setName(value)) {
      refresh(m_index);
      return;
    }

    auto* combo = m_form.get<glacier::ComboBox>("templates");
    auto labels = combo->items();
    int row = combo->currentIndex();
    if (row < 0 || size_t(row) >= labels.size()) {
      return;
    }

    labels.at(static_cast<std::size_t>(row)) = value;
    m_sync = true;
    combo->setItems(std::move(labels));
    combo->setCurrentIndex(row);
    m_sync = false;
  });

  m_form.get<glacier::TextEdit>("note")->textChanged.connect([this](std::string_view value) {
    if (!m_sync && !m_controller.setNote(value)) {
      refresh(m_index);
    }
  });

  m_form.button("add")->clicked.connect([this] {
    if (const auto index = m_controller.add(tr("New template"))) {
      m_index = *index;
      m_page = 0;
      // Keep a new template editable until the next filter pass, even if its default name does not match.
      refresh(m_index);
    }
  });

  m_form.button("remove")->clicked.connect([this] {
    if (const auto index = m_controller.remove(m_index)) {
      m_index = *index;
      m_page = 0;
      refresh();
    }
  });

  for (std::size_t channel = 0; channel < CHANNELS.size(); ++channel) {
    m_form.spin(CHANNELS.at(channel))->valueChanged.connect([this, channel](int value) {
      if (!m_sync && !m_controller.setChannel(channel, value)) {
        refresh(m_index);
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

record::RecordCommands* TemplateEditor::commandList() const {
  return m_commands.get();
}

void TemplateEditor::refresh() {
  refresh(-1);
}

void TemplateEditor::refresh(int reveal) {
  if (!m_commands || m_record.pages.category() != TemplateController::CATEGORY) {
    return;
  }

  const auto& records = m_controller.records();
  m_rows.clear();
  std::vector<std::string> labels;
  for (size_t i = 0; i < records.size(); ++i) {
    const auto& record = records.at(i);
    auto name = record::text(record, "name");
    if (!std::cmp_equal(i, reveal) && !m_filter.empty()) {
      const auto match = m_byName ? fold(name) : fold(std::format("{} {}", record::integer(record, "id"), name));
      if (!match.contains(m_filter)) {
        continue;
      }
    }

    m_rows.push_back(static_cast<int>(i));
    labels.push_back(std::move(name));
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

void TemplateEditor::changeType(int index) {
  if (index < 0 || std::cmp_greater_equal(index, TYPES.size())) {
    return;
  }

  if (m_controller.setType(TYPES.at(static_cast<std::size_t>(index)))) {
    show();
  } else {
    refresh(m_index);
  }
}

void TemplateEditor::show() {
  m_sync = true;
  m_record.path = m_index < 0 ? "" : std::format("/templates/{}", m_index);
  const auto item = m_controller.load();
  const bool valid = item.has_value();
  const auto type = m_controller.type();
  const bool event = type == Type::Event;
  const bool color = Color::supports(type);
  for (auto id : {"properties", "notes"}) {
    m_form.layout->widget(id)->setVisible(valid);
  }

  m_form.button("remove")->setEnabled(valid);
  m_form.layout->widget("contents")->setVisible(valid && !color);
  m_form.layout->widget("tone")->setVisible(valid && color);
  m_form.layout->widget("spacer")->setVisible(!valid || color);
  if (valid) {
    m_form.edit("name")->setText(item->name());
    auto* const note = m_form.get<glacier::TextEdit>("note");
    note->clearHistory();
    note->setText(item->note());
    auto* types = m_form.get<glacier::ComboBox>("type");
    types->setItems(event ? std::vector<std::string>{glacier::tr("Event")} : std::vector<std::string>{glacier::tr("Command"), glacier::tr("Tint"), glacier::tr("Flash")});
    types->setEnabled(!event);
    types->setCurrentIndex(event ? 0 : static_cast<int>(std::ranges::find(TYPES, type) - TYPES.begin()));
    if (color) {
      m_form.get<glacier::Label>("channel")->setText(type == Type::Flash ? glacier::tr("Alpha") : glacier::tr("Gray"));
      for (std::size_t channel = 0; channel < CHANNELS.size(); ++channel) {
        auto* spin = m_form.spin(CHANNELS.at(channel));
        spin->setRange(Color::minimum(type, channel), Color::MAXIMUM);
        spin->setValue(channel < item->parameters().size() ? item->parameters().at(channel) : 0);
      }
    } else {
      m_form.layout->widget("pages")->setVisible(event);
      if (event) {
        std::vector<std::string> labels;
        const int count = m_controller.pageCount();
        labels.reserve(static_cast<std::size_t>(count));
        for (int index = 0; index < count; ++index) {
          labels.push_back(glacier::trFormat("Page {}", index + 1));
        }

        m_page = std::clamp(m_page, 0, std::max(0, count - 1));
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
  const bool valid = m_controller.selectPage(m_page);
  m_form.table("commands")->setVisible(valid);
  m_form.layout->widget("invalid")->setVisible(!valid);
  if (!valid) {
    return;
  }

  const auto path = m_record.path + "/" + m_controller.key();
  m_commands->bindEncoded(
      m_controller.key(), m_controller.list(),
      [this, path] {
        return m_controller.matches(path);
      },
      [this, path](const record::Json& list, std::shared_ptr<const CommandHistory> history) {
        return m_controller.update(path, list, std::move(history));
      });
}

bool TemplateEditor::update(std::string_view path, const record::Json& list) {
  return m_controller.update(path, list);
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

  if (m_controller.list().is_array() && m_commands->handle(e, m_pointer)) {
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
