#include "Editor/Project/Import/LcfImportDialog.hpp"

#include "Editor/App/FormBindings.hpp"
#include "Editor/App/StartupProject.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/CommandDocument.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Project/Import/LcfImport.hpp"
#include "Editor/Project/Import/LcfImportController.hpp"
#include "Editor/Project/Import/LcfImportDialog.ui.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"

#include <cstddef>
#include <cstdint>
#include <format>
#include <magic_enum/magic_enum.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
namespace {
enum class ImportTab : std::int8_t {
  Maps,
  CommonEvents,
};

namespace render = glacier::render;
namespace util = glacier::util;
using glacier::Dialog;
using glacier::Rect;
using glacier::tr;
using glacier::trFormat;
using Mode = LcfImport::Mode;
using Json = LcfImport::Json;

const Json& field(const Json& object, std::string_view key) {
  static const Json missing;
  const auto found = object.find(key);
  return found == object.end() ? missing : *found;
}

const Json& at(const Json& array, int index) {
  static const Json missing;
  return array.is_array() && index >= 0 && static_cast<std::size_t>(index) < array.size() ? array.at(static_cast<std::size_t>(index)) : missing;
}

int idAt(const std::vector<int>& ids, int row) {
  return row >= 0 && static_cast<std::size_t>(row) < ids.size() ? ids.at(static_cast<std::size_t>(row)) : 0;
}

std::string caption(int id, std::string_view name) {
  return std::format("{:04} {}", id, name);
}
} // namespace

LcfImportDialog::LcfImportDialog()
: Dialog(tr("Import RPG Maker 2000/2003 Events"))
, m_form(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  FormBindings fields(*m_form, "LcfImportDialog");
  if (!fields.load<glacier::generated::LCF_IMPORT_DIALOG>()) {
    return;
  }

  fields.bind(m_browse, "browse");
  fields.bind(m_folder, "folder");
  fields.bind(m_load, "load");
  fields.bind(m_maker2000, "maker2000");
  fields.bind(m_maker2003, "maker2003");
  fields.bind(m_encoding, "encoding");
  fields.bind(m_tabs, "tabs");
  fields.bind(m_sources, "sources");
  fields.bind(m_events, "events");
  fields.bind(m_page, "sourcePage");
  fields.bind(m_commands, "commands");
  fields.bind(m_all, "all");
  fields.bind(m_event, "event");
  fields.bind(m_append, "page");
  fields.bind(m_commandsOnly, "commandsOnly");
  fields.bind(m_destinationLabel, "destination");
  fields.bind(m_target, "target");
  fields.bind(m_targetLabel, "targetLabel");
  fields.bind(m_targetPage, "targetPage");
  fields.bind(m_status, "status");
  fields.bind(m_footer, "footer");
  fields.bind(m_buttons.front(), "review");
  fields.bind(m_buttons.at(1), "cancel");
  m_ready = fields.valid() && std::cmp_equal(m_tabs->count(), magic_enum::enum_count<ImportTab>());
  if (!m_ready) {
    return;
  }

  m_commandFont = CommandView::bindCommandFont([this](const glacier::FontDescriptor& font) {
    if (m_commands->setFont(font)) {
      const auto width = glacier::FontManager::current().shape("00000", font).totalAdvance;
      m_commands->setFirstColumnWidth(glacier::util::max(68.F, glacier::util::ceil(width) + 12.F));
    }
  });

  m_status->setReadOnly(true);
  m_maker2003->setChecked(true);
  m_event->setChecked(true);
  m_browse->clicked.connect([this] {
    m_browsing = true;
  });
  m_picker.accepted.connect([this] {
    const auto bytes = m_picker.selectedPath().generic_u8string();
    m_folder->setText(std::string(bytes.begin(), bytes.end()));
    load();
  });

  m_load->clicked.connect([this] {
    load();
  });
  for (auto* edit : {m_folder, m_encoding}) {
    edit->textChanged.connect([this](std::string_view) {
      reset();
    });
  }

  m_maker2003->toggled.connect([this](bool) {
    reset();
  });
  m_tabs->currentChanged.connect([this](int) {
    showSources();
  });
  m_sources->rowSelected.connect([this](int row) {
    selectSource(row);
  });
  m_events->rowSelected.connect([this](int row) {
    selectEvent(row);
  });
  m_page->valueChanged.connect([this](int) {
    showCommands();
  });
  for (auto* button : {m_all, m_event, m_append, m_commandsOnly}) {
    button->toggled.connect([this](bool checked) {
      if (checked) {
        update();
      }
    });
  }

  m_target->currentIndexChanged.connect([this](int) {
    update();
  });
  m_targetPage->valueChanged.connect([this](int) {
    update();
  });
  m_buttons.front()->clicked.connect([this] {
    submit();
  });
  m_buttons.at(1)->clicked.connect([this] {
    reject();
  });
  finished.connect([this](glacier::DialogCode) {
    m_target->hidePopup();
    m_controller.setDestination({});
    reset();
  });
}

bool LcfImportDialog::open(Destination destination) {
  if (!m_ready || isOpen() || !destination.commit) {
    return false;
  }

  setTitle(tr("Import RPG Maker 2000/2003 Events"));
  m_box.refresh();
  m_controller.setDestination(std::move(destination));
  m_pointer = {};
  m_browsing = false;
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_syncing = true;
  m_event->setChecked(true);
  m_tabs->setCurrentIndex(magic_enum::enum_integer(ImportTab::Maps));
  m_events->setHeaders({tr("Event")});
  m_commands->setHeaders({tr("Code"), tr("Commands")});
  m_syncing = false;
  setOpen(true);
  reset();
  return true;
}

bool LcfImportDialog::common() const {
  return m_tabs->currentIndex() == magic_enum::enum_integer(ImportTab::CommonEvents);
}

bool LcfImportDialog::showTargets() const {
  return common() || m_append->isChecked() || m_commandsOnly->isChecked();
}

void LcfImportDialog::message(std::string text) {
  m_status->setText(std::move(text));
  m_status->clearHistory();
}

void LcfImportDialog::reset() {
  if (m_syncing) {
    return;
  }

  m_source = {};
  m_load->setEnabled(!m_folder->text().empty());
  m_tabs->setEnabled(false);
  showSources();
  message(tr("Choose a source project, then review the events to import. Map tiles are kept unchanged."));
}

void LcfImportDialog::load() {
  reset();
  if (!m_source.open(startup::path(m_folder->text()), m_maker2003->isChecked(), m_encoding->text())) {
    message(m_source.error());
    return;
  }

  m_syncing = true;
  m_tabs->setEnabled(true);
  m_tabs->setCurrentIndex(magic_enum::enum_integer(m_source.maps().empty() ? ImportTab::CommonEvents : ImportTab::Maps));
  m_syncing = false;
  showSources();
}

void LcfImportDialog::showSources() {
  if (m_syncing) {
    return;
  }

  m_syncing = true;
  m_sources->setHeaders({common() ? tr("Common Event") : tr("Map")});
  m_sources->clearRows();
  m_sourceIds.clear();
  const auto& names = common() ? m_source.commonEvents() : m_source.maps();
  for (const auto& [id, name] : names) {
    m_sourceIds.push_back(id);
    m_sources->addRow({caption(id, name)});
  }

  m_sources->setSelectedRow(names.empty() ? -1 : 0);
  m_syncing = false;
  selectSource(m_sources->selectedRow());
}

void LcfImportDialog::selectSource(int row) {
  if (m_syncing) {
    return;
  }

  m_syncing = true;
  m_events->clearRows();
  const int id = idAt(m_sourceIds, row);
  if (id > 0 && common()) {
    m_source.selectCommon(id);
  } else if (id > 0 && m_source.selectMap(id)) {
    for (const auto& event : m_source.events()) {
      const auto name = caption(event.value("id", 0), event.value("name", ""));
      m_events->addRow({std::format("{} ({}, {})", name, event.value("x", ""), event.value("y", ""))});
    }

    if (m_events->rowCount() > 0) {
      m_events->setSelectedRow(0);
    }
  }

  showDestinations();
  m_syncing = false;
  selectEvent(m_events->selectedRow());
}

void LcfImportDialog::selectEvent(int row) {
  if (m_syncing) {
    return;
  }

  m_syncing = true;
  const auto& pages = field(at(m_source.events(), row), "pages");
  m_page->setRange(1, util::max(1, static_cast<int>(pages.size())));
  m_page->setValue(1);
  m_page->setEnabled(pages.size() > 1);
  m_syncing = false;
  showCommands();
}

void LcfImportDialog::showCommands() {
  if (m_syncing) {
    return;
  }

  m_commands->clearRows();
  const auto& event = at(m_source.events(), m_events->selectedRow());
  const auto& page = at(field(event, "pages"), m_page->value() - 1);
  const auto& list = common() ? field(m_source.common(), "event_commands") : field(page, "list");
  if (list.is_array()) {
    CommandDocument document;
    document.load(list);
    int row = 0;
    for (const auto& item : list) {
      std::string caption;
      for (const auto& run : document.line(row++).runs) {
        caption += run.text;
      }

      if (caption.empty()) {
        caption = field(item, "parameters").dump(-1, ' ', false, Json::error_handler_t::replace);
      }

      m_commands->addRow({std::to_string(item.value("code", 0)), std::move(caption)});
    }
  }

  update();
}

void LcfImportDialog::showDestinations(int preferred) {
  m_targetIds.clear();
  if (m_sources->selectedRow() < 0) {
    m_target->setItems({});
    return;
  }

  std::vector<std::string> names;
  const auto* targets = &field(m_controller.destination().map, "events");
  int selected = m_controller.destination().eventId;
  if (common()) {
    targets = m_controller.commonEvents();
    selected = 0;
    for (const auto& pair : field(m_controller.destination().mappings, "common_mapping")) {
      if (at(pair, 0) == field(m_source.common(), "id") && at(pair, 1).is_number_integer()) {
        selected = pair.at(1).get<int>();
        break;
      }
    }
  }

  if (preferred > 0) {
    selected = preferred;
  }

  int current = 0;
  names.push_back(common() ? tr("Choose a common event") : tr("Choose an event"));
  m_targetIds.push_back(0);
  if (targets != nullptr && targets->is_array()) {
    for (std::size_t index = 1; index < targets->size(); ++index) {
      const auto& event = targets->at(index);
      if (!event.is_object()) {
        continue;
      }

      const int id = static_cast<int>(index);
      if (id == selected) {
        current = static_cast<int>(names.size());
      }

      const auto& name = field(event, "name");
      names.push_back(caption(id, name.is_string() ? name.get_ref<const std::string&>() : ""));
      m_targetIds.push_back(id);
    }
  }

  m_target->setItems(std::move(names));
  m_target->setCurrentIndex(current);
}

LcfImport::Request LcfImportDialog::request() const {
  const int sourceId = idAt(m_sourceIds, m_sources->selectedRow());
  Mode mode = Mode::Event;
  if (common()) {
    mode = Mode::Common;
  } else if (m_all->isChecked()) {
    mode = Mode::MapEvents;
  } else if (m_append->isChecked()) {
    mode = Mode::Page;
  } else if (m_commandsOnly->isChecked()) {
    mode = Mode::Commands;
  }

  int eventId = sourceId;
  if (mode != Mode::Common) {
    const auto& event = at(m_source.events(), m_events->selectedRow());
    eventId = event.is_object() ? event.value("id", 0) : 0;
  }

  return {
      .mode = mode,
      .mz = m_controller.destination().mz,
      .sourceMap = mode == Mode::Common ? 0 : sourceId,
      .sourceId = eventId,
      .sourcePage = m_page->value() - 1,
      .targetMap = m_controller.destination().mapId,
      .targetId = idAt(m_targetIds, m_target->currentIndex()),
      .targetPage = m_targetPage->value() - 1,
  };
}

void LcfImportDialog::update() {
  if (m_syncing) {
    return;
  }

  m_syncing = true;
  m_controller.invalidate();
  m_buttons.front()->setText(tr("Review"));
  const auto selected = request();
  const bool commands = selected.mode == Mode::Commands;
  m_target->setVisible(showTargets());
  m_targetLabel->setVisible(commands);
  m_targetPage->setVisible(commands);
  const auto& event = at(field(m_controller.destination().map, "events"), selected.targetId);
  const int pageCount = static_cast<int>(field(event, "pages").size());
  m_targetPage->setRange(1, util::max(1, pageCount));
  m_targetPage->setEnabled(pageCount > 1);
  m_destinationLabel->setText(common() ? tr("Replace common event") : trFormat("Destination map {}", m_controller.destination().mapId));
  const bool hasSource = m_sources->selectedRow() >= 0 && m_source.error().empty() && (common() ? m_source.common().is_object() : m_events->selectedRow() >= 0);
  const bool hasTarget = (!showTargets() || selected.targetId > 0) && (!commands || pageCount > 0);
  m_buttons.front()->setEnabled(hasSource && hasTarget);
  if (!m_source.error().empty()) {
    message(m_source.error());
  } else if (!hasSource) {
    message(common() ? tr("Select a source common event.") : tr("Select a source map with events."));
  } else if (!hasTarget) {
    message(common() ? tr("Choose the destination common event to replace.") : tr("Choose an existing destination event and page."));
  } else {
    message(trFormat("Source encoding: {}. Review the import before applying changes. ID and filename mappings come from Database → Mappings → LCF Import.", m_source.encoding()));
  }

  m_syncing = false;
}

void LcfImportDialog::submit() {
  if (!isOpen() || !m_buttons.front()->isEnabled()) {
    return;
  }

  const auto selection = request();
  if (m_controller.reviewed()) {
    const auto error = m_controller.commit();
    if (error.empty()) {
      accept();
    } else {
      if (common()) {
        m_syncing = true;
        showDestinations(selection.targetId);
        m_syncing = false;
      }

      update();
      message(error);
    }

    return;
  }

  const auto& source = common() ? m_source.common() : m_source.events();
  const auto& change = m_controller.prepare(selection, source);
  if (!change) {
    message(change.error);
    m_controller.invalidate();
    return;
  }

  std::string summary;
  switch (selection.mode) {
  case Mode::MapEvents:
    summary = trFormat("Add {} events to map {}. Existing events and tiles will be kept.", source.size(), selection.targetMap);
    break;
  case Mode::Event:
    summary = trFormat("Add event {} to map {} as event {}.", selection.sourceId, selection.targetMap, change.id);
    break;
  case Mode::Page:
    summary = trFormat("Append a page to event {} on map {}.", selection.targetId, selection.targetMap);
    break;
  case Mode::Commands:
    summary = trFormat("Append commands to page {} of event {} on map {}.", selection.targetPage + 1, selection.targetId, selection.targetMap);
    break;
  case Mode::Common: {
    const auto& name = field(change.before, "name");
    const auto label = caption(selection.targetId, name.is_string() ? name.get_ref<const std::string&>() : "");
    summary = trFormat("Replace common event {} with source common event {}.", label, selection.sourceId);
    break;
  }
  }

  for (const auto& warning : change.warnings) {
    summary += "\n" + warning;
  }

  message(std::move(summary));
  m_buttons.front()->setText(tr("Import"));
}

void LcfImportDialog::layout(Rect viewport) {
  if (!isOpen()) {
    return;
  }

  layoutIn(viewport, {.width = 990, .height = 690});
  m_form->setGeometry(contentsRect().inset({.left = 12, .top = 10, .right = 12, .bottom = 6}));
  m_box.layout(m_footer->geometry(), m_buttons);
}

void LcfImportDialog::handle(render::Renderer& renderer, const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }

  if (m_target->isPopupVisible()) {
    m_target->handlePopupEvent(event);
    return;
  }

  layout(viewport);
  if (handleMove(event, viewport)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (event.type == KeyTab && event.control && m_tabs->isEnabled()) {
    m_form->handleEvent({.type = FocusLost});
    m_tabs->setCurrentIndex(magic_enum::enum_integer(common() ? ImportTab::Maps : ImportTab::CommonEvents));
    m_tabs->setFocused(true);
    layout(viewport);
    return;
  }

  m_pointer.update(event);
  const glacier::Vec2 point{.x = event.x, .y = event.y};
  if (showTargets() && ((event.type == MouseDown && event.button == 1 && m_target->geometry().contains(point)) || (m_target->isFocused() && (event.type == KeyEnter || event.type == KeySpace)))) {
    glacier::FocusChain(*m_form).handleEvent(event);
    m_target->showPopup(renderer);
    return;
  }

  if (event.type == MouseDown && m_tabs->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
  }

  if (m_tabs->handleEvent(event)) {
    return;
  }

  if (common() ? handleViewScrollBars(event, {m_sources, m_commands}) : handleViewScrollBars(event, {m_sources, m_events, m_commands})) {
    return;
  }

  for (auto* table : {m_sources, m_events, m_commands}) {
    if (event.type == MouseLeave || event.type == FocusLost) {
      table->clearHover();
    }

    if (table == m_events && common()) {
      continue;
    }

    if (event.type == MouseWheel && table->geometry().contains(m_pointer.position)) {
      table->handleWheel(event.y, m_pointer.position);
      return;
    }

    if (event.type == MouseDown && event.button == 1 && table->geometry().contains(point)) {
      glacier::FocusChain(*m_form).handleEvent(event);
      table->handleClick(point, event.clicks);
      return;
    }
  }

  if (event.type == KeyEnter && (m_folder->isFocused() || m_encoding->isFocused()) && m_load->isEnabled()) {
    load();
    return;
  }

  // A double click on Review must not also confirm the replacement.
  if (m_controller.reviewed() && event.type == MouseDown && event.clicks > 1 && m_buttons.front()->geometry().contains(point)) {
    return;
  }

  m_form->handleEvent(event);
  if (event.type == MouseMove) {
    m_sources->handleMouseMove(point);
    if (!common()) {
      m_events->handleMouseMove(point);
    }

    m_commands->handleMouseMove(point);
  }

  if (m_browsing && isOpen()) {
    m_browsing = false;
    m_picker.open({.mode = glacier::FileDialog::Mode::Directory, .title = tr("Choose an RPG Maker 2000/2003 project"), .directory = startup::path(m_folder->text())}, &renderer.window());
  }
}

void LcfImportDialog::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  m_picker.poll();
  m_target->pollPopupEvents();
  const auto& metrics = renderer.window().displayMetrics();
  const Rect viewport{.width = metrics.logicalViewportWidth(), .height = metrics.logicalViewportHeight()};
  layout(viewport);
  renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
  Dialog::render(renderer, theme);
  if (m_target->isPopupVisible()) {
    m_target->renderPopup(renderer, theme);
  }

  if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  }
}
} // namespace editor
