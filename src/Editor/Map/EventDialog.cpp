#include "Editor/App/ButtonInput.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/EventDialog.ui.hpp"
#include "Editor/Map/EventForm.ui.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"

#include "Database/ColorFormatter.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandRows.hpp"
#include "Database/EventCode.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/App/NoticeDialog.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/Commands/CommandIcon.hpp"
#include "Editor/Map/Commands/CommandView.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include "Editor/Map/EventDefaults.hpp"
#include "Editor/Map/EventDialog.hpp"
#include "Editor/Map/EventImageBox.hpp"
#include "Editor/Map/EventLocaleDialog.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/widgets/containers/Viewport.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <algorithm>
#include <format>

namespace editor {
using Kind = ::ClipboardManager::Kind;

namespace {
using Json = nlohmann::ordered_json;

struct Choice {
  const char* key;
  int first;
  int fallback;
  std::vector<const char*> labels;
};

const Choice CHOICES[]{
    {"trigger", 0, 0, {trNoop("Action Button"), trNoop("Player Touch"), trNoop("Event Touch"), trNoop("Autorun"), trNoop("Parallel")}},
    {"priorityType", 0, 1, {trNoop("Below Characters"), trNoop("Same as Characters"), trNoop("Above Characters")}},
    {"moveType", 0, 0, {trNoop("Fixed"), trNoop("Random"), trNoop("Approach"), trNoop("Custom")}},
    {"moveSpeed", 1, 3, {trNoop("1/8 Speed"), trNoop("1/4 Speed"), trNoop("1/2 Speed"), trNoop("Normal"), trNoop("2× Speed"), trNoop("4× Speed")}},
    {"moveFrequency", 1, 3, {trNoop("Lowest"), trNoop("Lower"), trNoop("Normal"), trNoop("Higher"), trNoop("Highest")}},
};

constexpr std::array TOGGLES{"walkAnime", "stepAnime", "directionFix", "through"};

std::string text(const Json& object, const char* key) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return {};
  }

  if (it->is_string()) {
    return it->get<std::string>();
  }

  return it->is_number_integer() ? it->dump() : std::string{};
}

int number(const Json& object, const char* key, int fallback) {
  const auto it = object.find(key);
  return it != object.end() && it->is_number_integer() && *it >= 0 && *it <= 1000000 ? it->get<int>() : fallback;
}

} // namespace

EventDialog::~EventDialog() = default;

EventDialog::EventDialog()
: glacier::Dialog(glacier::tr("Event"))
, m_shell(emplaceChild<glacier::JsonLayout>()) {
  setOpen(false);
  setResizable(true);
  setMinimumSize({.width = 640, .height = 520});
  FormBindings shell(*m_shell, "EventDialog");
  if (!shell.load<glacier::generated::EVENT_DIALOG>()) {
    return;
  }

  shell.bind(m_area, "eventArea");
  shell.bind(m_status, "eventStatus");
  shell.bind(m_buttonRow, "eventFooter");
  shell.bind(m_resetPage, "resetPage");
  shell.bind(m_detach, "detachEvent");
  auto& [acceptButton, cancelButton, applyButton] = m_buttons;
  shell.bind(acceptButton, "acceptEvent");
  shell.bind(cancelButton, "cancelEvent");
  shell.bind(applyButton, "applyEvent");
  if (!shell.valid()) {
    return;
  }

  m_footerHeight = m_buttonRow->minimumSize().height;
  m_detach->clicked.connect([this] {
    setDetached(!m_detached);
  });

  m_resetPage->clicked.connect([this] {
    changePage(PageAction::Clear);
  });

  m_viewport = m_area->emplaceChild<glacier::Viewport>();
  m_viewport->setObjectName("eventView");
  m_form = m_viewport->emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerType<EventImageBox>("EventImageBox");
  m_form->factory().registerType<EventPageExtras>("EventPageExtras");
  m_form->factory().registerType<CommandView>("CommandView");
  FormBindings body(*m_form, "EventForm");
  if (!body.load<glacier::generated::EVENT_FORM>()) {
    return;
  }

  body.bind(m_insertKeys, "insertLocaleKeys");
  if (!body.valid()) {
    return;
  }

  m_insertKeys->clicked.connect([this] {
    chooseLocaleKeys();
  });

  auto* panes = m_form->widget("eventBody");
  auto* settings = m_form->widget("pageSettings");
  m_contents = m_form->widget("contents");
  m_commandButtons = m_form->widget("commandButtons");
  if (panes == nullptr || settings == nullptr || m_contents == nullptr || m_commandButtons == nullptr || settings->parent() != panes || m_contents->parent() != panes) {
    return;
  }

  // Keep the form's control bindings when mounting its two panes in the splitter.
  m_settingsWidth = settings->minimumSize().width;
  auto* layout = panes->setLayout<glacier::HBoxLayout>();
  layout->setMargins({});
  m_split = panes->emplaceChild<glacier::Splitter>();
  m_split->setObjectName("eventSplit");
  m_settings = m_split->emplaceChild<glacier::ScrollArea>();
  m_settings->setObjectName("settingsScroll");
  m_settings->adoptChild(panes->takeChild(settings));
  m_settings->setContentWidget(settings);
  m_split->adoptChild(panes->takeChild(m_contents));
  m_split->setWidgets(m_settings, m_contents);
  layout->addWidget(m_split, 1);

  m_commands = dynamic_cast<CommandView*>(m_form->widget("commands"));
  m_tabs = dynamic_cast<glacier::TabWidget*>(m_form->widget("pages"));
  m_image = dynamic_cast<EventImageBox*>(m_form->widget("image"));
  m_extras = dynamic_cast<EventPageExtras*>(m_form->widget("extras"));
  auto* route = dynamic_cast<glacier::PushButton*>(m_form->widget("route"));
  if (!m_commands || !m_form->widget("pageNameGroup") || !m_form->widget("properties") || !m_tabs || !m_extras || !m_image || !route) {
    return;
  }

  for (const auto* id : {"name", "note"}) {
    auto* input = dynamic_cast<glacier::LineEdit*>(m_form->widget(id));
    if (!input) {
      return;
    }

    input->textChanged.connect([this, id](std::string_view value) {
      if (value != text(m_draft, id)) {
        m_draft[id] = value;
      }
    });
  }

  route->clicked.connect([this] {
    if (auto* page = currentPage()) {
      routeRequested.emit(page);
    }
  });

  static_cast<glacier::LineEdit*>(m_form->widget("pageName"))->textChanged.connect([this](std::string_view name) {
    const int index = m_tabs->currentIndex();
    const auto pages = pageController();
    if (!m_loading && pages.rename(index, name)) {
      m_tabs->setTabText(index, pages.title(index));
    }
  });

  m_commands->foldRequested.connect([this](int visual) {
    if (visual < 0 || visual >= int(m_visibleCommands.size())) {
      return;
    }

    const int row = m_visibleCommands[visual];
    if (!m_folded.erase(row)) {
      m_folded.insert(row);
    }

    refreshCommands(row, true);
  });

  for (const auto* action : {"Insert", "Edit", "Copy", "Paste", "Up", "Down", "Delete"}) {
    auto* button = dynamic_cast<glacier::PushButton*>(m_form->widget(std::string("cmd") + action));
    if (!button) {
      return;
    }

    button->clicked.connect([this, action] {
      commandAction(action);
    });
  }

  m_commandDialog.accepted.connect([this] {
    commitCommand(m_commandDialog.command());
  });

  m_tabs->setMovable(true);
  m_tabs->tabAddRequested.connect([this] {
    changePage(PageAction::Add);
  });

  m_tabs->currentChanged.connect([this](int) {
    if (!m_loading) {
      showPage();
    }
  });

  m_tabs->tabMoved.connect([this](int from, int to) {
    movePage(from, to);
  });

  m_tabs->tabCloseRequested.connect([this](int index) {
    closePage(index);
  });

  auto* menu = m_pageMenu.addMenu("");
  const auto addAction = [&](PageAction action, std::string shortcut) {
    auto* item = menu->emplaceChild<glacier::Action>("");
    item->setShortcut(std::move(shortcut));
    item->triggered.connect([this, action](bool) {
      changePage(action);
    });

    menu->addAction(item);
    m_pageActions[size_t(action)] = item;
  };
#ifdef __APPLE__
  const std::string modifier = "Cmd+";
#else
  const std::string modifier = "Ctrl+";
#endif
  addAction(PageAction::Add, "");
  addAction(PageAction::Cut, modifier + "X");
  addAction(PageAction::Copy, modifier + "C");
  addAction(PageAction::Paste, modifier + "V");
  addAction(PageAction::Remove, "Ctrl+Delete");
  addAction(PageAction::Clear, "Delete");
  auto* commands = m_commandMenu.addMenu("");
  auto addCommand = [this, commands](CommandAction action, const char* name, std::string shortcut) {
    auto* item = commands->emplaceChild<glacier::Action>("");
    item->setShortcut(std::move(shortcut));
    item->triggered.connect([this, name](bool) {
      commandAction(name);
    });

    commands->addAction(item);
    m_commandActions[size_t(action)] = item;
  };

  addCommand(CommandAction::Insert, "Insert", "");
  addCommand(CommandAction::Edit, "Edit", "Enter");
  addCommand(CommandAction::Cut, "Cut", modifier + "X");
  addCommand(CommandAction::Copy, "Copy", modifier + "C");
  addCommand(CommandAction::Paste, "Paste", modifier + "V");
  addCommand(CommandAction::Delete, "Delete", "Delete");
  for (const auto& choice : CHOICES) {
    auto* combo = dynamic_cast<glacier::ComboBox*>(m_form->widget(choice.key));
    if (!combo) {
      return;
    }

    combo->currentIndexChanged.connect([this, &choice](int index) {
      if (auto* page = currentPage(); page && !m_loading) {
        (*page)[choice.key] = choice.first + index;
      }

      if (std::string_view(choice.key) == "moveType") {
        m_form->widget("route")->setEnabled(index == 3 && currentPage());
      }
    });
  }

  for (const auto* id : TOGGLES) {
    auto* button = dynamic_cast<glacier::CheckBox*>(m_form->widget(id));
    if (!button) {
      return;
    }

    button->toggled.connect([this, id](bool checked) {
      if (auto* page = currentPage(); page && !m_loading) {
        (*page)[id] = checked;
      }
    });
  }

  m_buttons[0]->clicked.connect([this] {
    save(true);
  });

  m_buttons[2]->clicked.connect([this] {
    save(false);
  });

  m_buttons[1]->clicked.connect([this] {
    reject();
  });

  auto translate = [this] {
    setTitle(glacier::tr("Event"));
    m_pageActions[size_t(PageAction::Add)]->setText(glacier::tr("New Event Page"));
    m_pageActions[size_t(PageAction::Cut)]->setText(glacier::tr("Cut Event Page"));
    m_pageActions[size_t(PageAction::Copy)]->setText(glacier::tr("Copy Event Page"));
    m_pageActions[size_t(PageAction::Paste)]->setText(glacier::tr("Paste Event Page"));
    m_pageActions[size_t(PageAction::Remove)]->setText(glacier::tr("Delete Event Page"));
    m_pageActions[size_t(PageAction::Clear)]->setText(glacier::tr("Reset Page"));
    m_commandActions[size_t(CommandAction::Insert)]->setText(glacier::tr("New…"));
    m_commandActions[size_t(CommandAction::Edit)]->setText(glacier::tr("Edit…"));
    m_commandActions[size_t(CommandAction::Cut)]->setText(glacier::tr("Cut"));
    m_commandActions[size_t(CommandAction::Copy)]->setText(glacier::tr("Copy"));
    m_commandActions[size_t(CommandAction::Paste)]->setText(glacier::tr("Paste"));
    m_commandActions[size_t(CommandAction::Delete)]->setText(glacier::tr("Delete"));
    for (const auto& choice : CHOICES) {
      std::vector<std::string> labels;
      for (const auto* label : choice.labels) {
        labels.push_back(glacier::tr(label));
      }

      static_cast<glacier::ComboBox*>(m_form->widget(choice.key))->setItems(std::move(labels));
    }

    if (isOpen()) {
      showPage();
    }
  };

  translate();
  m_translationChange = glacier::translations().changed.connectScoped(std::move(translate));
  m_ready = true;
}

void EventDialog::setCommandFont(const glacier::FontDescriptor& font) {
  if (!m_commands) {
    return;
  }

  m_commandFont = font;
  m_commands->setCommandFont(font);
  if (isOpen()) {
    const int visual = m_commands->selectedRow();
    refreshCommands(visual >= 0 && visual < int(m_visibleCommands.size()) ? m_visibleCommands[visual] : 0, true);
  }
}

void EventDialog::configurePickers(bool grouped, bool mz, const EventPageExtras::NameProvider& names) {
  m_commandDialog.setMZ(mz);
  if (!m_extras) {
    return;
  }

  m_extras->refreshObjects(names);
  m_commandDialog.setSwitchSource(m_extras);
  m_extras->setGroupedObjects(grouped);
}

void EventDialog::setHideDisabledValues(bool hide) {
  if (m_extras) {
    m_extras->setHideDisabledValues(hide);
  }
}

void EventDialog::chooseLocaleKeys() {
  auto* page = currentPage();
  if (!isOpen() || m_locale || !m_extensionsEnabled || !m_extensions.locale || page == nullptr || !page->contains("list")) {
    return;
  }

  const auto required = EventCommandEditor(page->at("list")).localeKeyCount();
  const auto insert = [this, current = m_tabs->currentIndex()](std::string_view input) -> std::string {
    auto* target = currentPage();
    if (target == nullptr || !target->contains("list") || m_tabs->currentIndex() != current || !m_extensionsEnabled || !m_extensions.locale) {
      return glacier::tr("The event page has changed. Reopen the dialog and try again.");
    }

    const auto* locale = m_extensions.locale();
    if (!locale) {
      return glacier::tr("Could not read the English locale for this map.");
    }

    auto& list = target->at("list");
    record();
    auto error = EventCommandEditor(list).insertLocaleKeys(input, *locale);
    if (!error.empty()) {
      return error;
    }

    const int visual = m_commands->selectedRow();
    m_document.load(list);
    refreshCommands(visual >= 0 && std::cmp_less(visual, m_visibleCommands.size()) ? m_visibleCommands.at(static_cast<std::size_t>(visual)) : 0, true);
    record();
    m_status->setText(glacier::tr("Locale keys inserted on this page."));
    return {};
  };

  m_locale = std::make_unique<EventLocaleDialog>();
  m_locale->setLayoutDirection(layoutDirection());
  if (!m_locale->open(required, insert)) {
    m_locale.reset();
    m_status->setText(glacier::tr("Could not open the locale key editor."));
  }
}

void EventDialog::open(const Json& event, int mapWidth, int mapHeight, bool extensionsEnabled) {
  if (!m_ready || !event.is_object() || mapWidth <= 0 || mapHeight <= 0) {
    return;
  }

  if (m_commandDialog.isOpen()) {
    m_commandDialog.reject();
  }

  m_resetPrompt.reset();
  m_locale.reset();
  m_footer.refresh();
  m_buttonRow->setFixedHeight(glacier::util::max(m_footerHeight, m_footer.metrics().height));
  m_bounds = {};
  m_pointer = {};
  m_pageMenu.closeMenus();
  m_commandMenu.closeMenus();
  m_history.clear();
  m_revision = 0;
  m_image->setPage(nullptr);
  m_extras->setPage(nullptr);
  m_draft = event;
  m_extensionsEnabled = extensionsEnabled;
  m_insertKeys->setVisible(extensionsEnabled);
  m_form->widget("pageNameGroup")->setVisible(extensionsEnabled);
  m_form->widget("pageName")->setVisible(extensionsEnabled);
  m_settings->setScrollOffsetY(0);
  m_pendingPopup = nullptr;
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  for (const auto* id : {"name", "note"}) {
    m_form->setValue(id, text(event, id));
  }

  m_status->setText({});
  syncTabs(0);
  m_tabs->setFocused(true);
  record();
  m_baseline = m_draft;
  setOpen(true);
}

bool EventDialog::selectReference(int page, int step) {
  if (!isOpen()) {
    return false;
  }

  const auto* target = pageController().page(page);
  if (target == nullptr) {
    return false;
  }

  // Validate before changing tabs. A command may have disappeared since the search.
  if (step >= 0) {
    const auto list = target->find("list");
    if (list == target->end() || !list->is_array() || std::cmp_greater_equal(step, list->size())) {
      return false;
    }
  }

  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  syncTabs(page);
  m_tabs->setFocused(step < 0);
  m_commands->setFocused(step >= 0);
  if (step >= 0) {
    // syncTabs unfolds the page, so each source row has the same visual index.
    selectCommand(step, false, false);
  }

  return true;
}

Json* EventDialog::currentPage() {
  return pageController().page(m_tabs->currentIndex());
}

void EventDialog::syncTabs(int current) {
  m_loading = true;
  const auto pages = pageController();
  const int count = pages.count();
  while (m_tabs->count() > count) {
    m_tabs->removeTab(m_tabs->count() - 1);
  }

  while (m_tabs->count() < count) {
    m_tabs->addTab(pages.title(m_tabs->count()));
  }

  for (int i = 0; i < count; ++i) {
    m_tabs->setTabText(i, pages.title(i));
  }

  m_tabs->setTabsClosable(pages.canRemove());
  if (count) {
    m_tabs->setCurrentIndex(current);
  }

  showPage();
}

void EventDialog::showPage() {
  m_loading = true;
  const auto pages = pageController();
  auto* page = currentPage();
  m_form->widget("pageName")->setEnabled(m_extensionsEnabled && page);
  m_form->setValue("pageName", pages.name(m_tabs->currentIndex()));
  m_insertKeys->setEnabled(m_extensionsEnabled && m_extensions.locale && page != nullptr && page->contains("list"));
  m_resetPage->setEnabled(page != nullptr);
  m_image->setPage(page);
  m_extras->setPage(page);
  m_form->widget("route")->setEnabled(page && number(*page, "moveType", 0) == 3);
  m_tabs->setAddButtonVisible(pages.canInsert());
  m_form->widget("properties")->setEnabled(page != nullptr);
  for (const auto& choice : CHOICES) {
    auto* combo = static_cast<glacier::ComboBox*>(m_form->widget(choice.key));
    combo->hidePopup();
    combo->setEnabled(page != nullptr);
    combo->setCurrentIndex(page ? number(*page, choice.key, choice.fallback) - choice.first : 0);
  }

  for (const auto* id : TOGGLES) {
    bool checked = false;
    if (page) {
      const auto it = page->find(id);
      checked = it != page->end() && it->is_boolean() && it->get<bool>();
    }

    auto* toggle = static_cast<glacier::CheckBox*>(m_form->widget(id));
    toggle->setEnabled(page != nullptr);
    toggle->setChecked(checked);
  }

  refreshCommands(0);
  m_loading = false;
}

void EventDialog::setTiles(const MapTiles* tiles) {
  if (m_image) {
    m_image->setTiles(tiles);
  }
}

void EventDialog::refreshCommands(int selected, bool keepFolds) {
  if (!keepFolds) {
    m_folded.clear();
    m_reversed.clear();
  }

  m_visibleCommands.clear();
  m_anchor = m_selectionFirst = m_selectionLast = -1;
  m_commands->reset();
  m_commands->setHeaders({glacier::tr("Step"), glacier::tr("Command Operation")});
  m_commands->setColumnAlignment(0, glacier::Alignment::Trailing);
  auto* page = currentPage();
  if (!page) {
    return;
  }

  auto list = page->find("list");
  if (list == page->end() || !list->is_array()) {
    return;
  }

  if (!keepFolds) {
    m_document.load(*list);
  }

  EventCommandEditor model(*list);
  int visual = 0;
  for (int row = 0; row < int(list->size()); ++row) {
    const auto& command = m_document.rows()[row];
    const int end = model.foldEnd(row);
    const bool collapsed = end > row && m_folded.contains(row);

    if (row <= selected) {
      visual = int(m_visibleCommands.size());
    }

    m_visibleCommands.push_back(row);
    const auto& line = m_document.line(row);
    m_commands->append(line.step ? std::to_string(line.step) : std::string{}, end > row, collapsed, command.indent);
    const int type = command.code;
    m_commands->setCommand(type, line.runs, ResourceManager::instance()->loadEditorTexture(commandIconPath(type)));
    if (collapsed) {
      row = end;
    }
  }

  m_commands->setModel(m_document.rows(), m_visibleCommands);
  for (int index = 0; index < int(m_visibleCommands.size()); ++index) {
    const int row = m_visibleCommands[index];
    const int end = model.foldEnd(row);
    if (end <= row || m_folded.contains(row)) {
      continue;
    }

    const auto next = std::ranges::upper_bound(m_visibleCommands, end);
    const int code = m_document.rows()[row].code;
    const bool separateEnd = rpgm::CommandPairs::separateEnd(static_cast<EventCode>(code));
    const int target = glacier::util::min(int(m_visibleCommands.size()) - 1, int(next - m_visibleCommands.begin()) - (separateEnd ? 0 : 1));
    m_commands->connectRows(index, target, m_document.rows()[row].indent);
  }

  if (!m_visibleCommands.empty()) {
    selectCommand(visual, false, false);
  }
}

void EventDialog::selectCommand(int visualRow, bool extend, bool whole, bool alt) {
  auto* page = currentPage();
  if (!page || !page->contains("list") || visualRow < 0 || visualRow >= int(m_visibleCommands.size())) {
    return;
  }

  EventCommandEditor model((*page)["list"]);
  const int row = m_visibleCommands.at(m_commands->ownerRow(visualRow));
  if (!extend || m_anchor < 0) {
    m_anchor = row;
  }

  const bool partner = alt && !whole;
  bool reverse = false;
  if (partner && model.previousArm(row).first >= 0) {
    reverse = !m_reversed.erase(row);
    if (reverse) {
      m_reversed.insert(row);
    }
  }

  // Alt+Shift resolves a partner without replacing the Shift anchor.
  // The focused separator is highlighted independently from the editable arm.
  const auto range = partner ? model.partnerSelection(row, reverse) : model.selection(m_anchor, row, whole);
  if (extend && !alt && !whole && number((*page)["list"][row], "code", -1) == 0 && range.last != row) {
    return;
  }

  m_selectionFirst = range.first;
  m_selectionLast = range.last;
  m_commands->selectGroup(visualRow);
  const auto first = std::ranges::lower_bound(m_visibleCommands, range.first);
  const auto end = std::ranges::upper_bound(m_visibleCommands, range.last);
  if (first < end) {
    m_commands->setSelectionRange(int(first - m_visibleCommands.begin()), int(end - m_visibleCommands.begin()) - 1);
  } else {
    m_commands->setSelectionRange(-1, -1);
  }
}

void EventDialog::commitCommand(const Json& command) {
  auto* page = currentPage();
  if (!page) {
    return;
  }

  auto& list = (*page)["list"];
  if (list.is_null()) {
    list = Json::array();
  }

  if (!list.is_array()) {
    return;
  }

  EventCommandEditor model(list);
  const int type = number(command, "code", 0);
  const bool message =
      (type == std::to_underlying(EventCode::Show_Text) && m_commandDialog.isMessage()) || (type == std::to_underlying(EventCode::Show_Scrolling_Text) && m_commandDialog.isScrolling());
  const int result = message    ? model.setMessage(m_commandRow, command, m_commandDialog.dialogue(), m_insert, m_commandDialog.batchEntry())
                     : m_insert ? model.insert(m_commandRow, command)
                                : model.replace(m_commandRow, command);
  if (result >= 0) {
    if (!command.is_array() && number(list[result], "code", 0) == std::to_underlying(EventCode::Conditional_Branch)) {
      model.setElseBranch(result, m_commandDialog.wantsElseBranch());
    }

    refreshCommands(result);
    record();
  } else {
    m_status->setText(glacier::tr("Command cannot be placed here."));
  }
}

void EventDialog::commandAction(std::string_view action) {
  auto* page = currentPage();
  if (!page) {
    return;
  }

  auto found = page->find("list");
  if (found != page->end() && !found->is_array()) {
    return;
  }

  Json empty = Json::array();
  auto& list = found == page->end() ? empty : *found;
  EventCommandEditor model(list);
  const int visual = m_commands->selectedRow();
  const int row = visual >= 0 && visual < int(m_visibleCommands.size()) ? m_visibleCommands[visual] : 0;
  if (action == "Insert" || action == "Edit") {
    m_insert = action == "Insert" || list.empty() || number(list[row], "code", 0) == 0;
    m_commandRow = row;
    if (!m_insert && model.generated(row)) {
      return;
    }

    const auto command = m_insert ? Json::object() : model.merged(row);
    const auto code = number(command, "code", 0);
    m_commandDialog.setRouteContext(m_routeMap, m_draft, *page);
    auto dialogue = (code == std::to_underlying(EventCode::Show_Text) || code == std::to_underlying(EventCode::Show_Scrolling_Text)) ? model.messageText(row) : std::optional<std::string>("");
    if (!dialogue) {
      m_status->setText(glacier::tr("Cannot edit a message with malformed text lines."));
      return;
    }

    m_commandDialog.open(command, !m_insert && model.elseRow(row) >= 0, std::move(*dialogue));
    return;
  }

  EventCommandEditor::Range selection{m_selectionFirst, m_selectionLast};
  const auto block = model.block(row);
  if ((action == "Cut" || action == "Delete") && block.first == row && selection.first == row && selection.last < block.last) {
    selection = block;
  }

  if (action == "Copy" || action == "Cut") {
    const auto commands = model.copy(selection);
    if (commands.empty()) {
      return;
    }

    auto& clipboard = ::ClipboardManager::instance();
    if (!clipboard.set(Kind::EventCommand, commands)) {
      m_status->setText(glacier::tr("Could not copy commands."));
      return;
    }

    m_status->setText(action == "Copy" ? glacier::tr("Commands copied") : glacier::tr("Commands cut"));
    if (action == "Copy") {
      return;
    }

    action = "Delete";
  }

  int selected = -1;
  if (action == "Paste") {
    auto data = ::ClipboardManager::instance().get(Kind::EventCommand);
    if (data && data->is_array()) {
      selected = model.insert(row, *data);
    }
  } else if (action == "Delete") {
    const auto target = model.editable(selection);
    if (model.erase(selection)) {
      selected = target.first;
    }
  } else if (action == "Up" && block.first > 0) {
    selected = model.move(row, block.first - 1);
  } else if (action == "Down" && block.first >= 0) {
    const auto next = model.block(block.last + 1);
    if (next.first == block.last + 1) {
      selected = model.move(row, next.last + 1);
    }
  }

  if (selected >= 0) {
    if (found == page->end()) {
      (*page)["list"] = std::move(empty);
    }

    refreshCommands(selected);
    record();
  }
}

bool EventDialog::handleContextMenu(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  const glacier::Vec2 point{event.x, event.y};
  for (auto* menu : {&m_pageMenu, &m_commandMenu}) {
    if (menu->openMenuIndex() >= 0) {
      if (event.type == FocusLost) {
        menu->closeMenus();
        return false;
      }

      if (event.type == MouseDown) {
        if (event.button == 1) {
          menu->handleClick(point);
        } else {
          menu->closeMenus();
        }
      } else if (event.type == MouseMove) {
        menu->handleMouseMove(point);
      } else {
        menu->handleKey(event);
      }

      return true;
    }
  }

  const bool keyboard = event.type == KeyMenu;
  if (!keyboard && !(event.type == MouseDown && event.button == 3 && m_viewport->geometry().contains(point))) {
    return false;
  }

  const auto open = [&](glacier::MenuBar& menu, glacier::Rect target) {
    const auto anchor = keyboard ? glacier::Vec2{target.x, target.bottom()} : point;
    const auto popup = menu.dropdownRect(0);
    menu.setGeometry({glacier::util::max(viewport.x, glacier::util::min(anchor.x, viewport.right() - popup.width)) - (popup.x - menu.geometry().x),
                      glacier::util::max(viewport.y, glacier::util::min(anchor.y, viewport.bottom() - popup.height)), 0, 0});
    menu.clearHover();
    if (keyboard) {
      menu.handleKey(event);
    } else {
      menu.setOpenMenuIndex(0);
    }
  };

  if (keyboard ? m_commands->isFocused() : m_commands->geometry().contains(point)) {
    auto* page = currentPage();
    const int visual = keyboard ? m_commands->selectedRow() : m_commands->rowAt(point);
    if (!page || visual < 0 || visual >= int(m_visibleCommands.size())) {
      return false;
    }

    if (!keyboard) {
      glacier::FocusChain(*m_form).handleEvent(event);
      if (!m_commands->isRowSelected(visual)) {
        selectCommand(visual, false, false);
      }
    }

    record();
    EventCommandEditor model((*page)["list"]);
    const int row = m_visibleCommands[m_commands->selectedRow()];
    const bool canEdit = !model.generated(row) && number((*page)["list"][row], "code", 0) > 0;
    const bool canCopy = model.editable({m_selectionFirst, m_selectionLast}).first >= 0;
    const auto block = model.block(row);
    const bool canRemove = canCopy || (block.first == row && block.last > row);
    m_commandActions[size_t(CommandAction::Edit)]->setEnabled(canEdit);
    m_commandActions[size_t(CommandAction::Cut)]->setEnabled(canRemove);
    m_commandActions[size_t(CommandAction::Copy)]->setEnabled(canCopy);
    m_commandActions[size_t(CommandAction::Paste)]->setEnabled(::ClipboardManager::instance().has(Kind::EventCommand));
    m_commandActions[size_t(CommandAction::Delete)]->setEnabled(canRemove);
    open(m_commandMenu, m_commands->rowRect(visual));
    return true;
  }

  if (!(keyboard ? m_tabs->isFocused() : m_tabs->geometry().contains(point))) {
    return false;
  }

  if (!keyboard) {
    glacier::FocusChain(*m_form).handleEvent(event);
    const int index = m_tabs->tabAt(point);
    if (index >= 0) {
      m_tabs->setCurrentIndex(index);
    }
  }

  record();
  const auto pages = pageController();
  const bool canAdd = pages.canInsert();
  const bool canRemove = pages.canRemove();
  m_pageActions[size_t(PageAction::Add)]->setEnabled(canAdd);
  m_pageActions[size_t(PageAction::Cut)]->setEnabled(canRemove && currentPage());
  m_pageActions[size_t(PageAction::Copy)]->setEnabled(currentPage());
  m_pageActions[size_t(PageAction::Paste)]->setEnabled(canAdd && ::ClipboardManager::instance().has(Kind::EventPage));
  m_pageActions[size_t(PageAction::Remove)]->setEnabled(canRemove);
  m_pageActions[size_t(PageAction::Clear)]->setEnabled(currentPage());
  const auto tab = m_tabs->count() ? m_tabs->tabRect(m_tabs->currentIndex()) : m_tabs->geometry();
  open(m_pageMenu, tab);
  return true;
}

void EventDialog::changePage(PageAction action) {
  auto* page = currentPage();
  if (action == PageAction::Copy || action == PageAction::Cut) {
    if (!page || (action == PageAction::Cut && m_tabs->count() <= 1)) {
      return;
    }

    auto& clipboard = ::ClipboardManager::instance();
    if (!clipboard.set(Kind::EventPage, *page)) {
      m_status->setText(glacier::tr("Could not copy page."));
      return;
    }

    m_status->setText(action == PageAction::Cut ? glacier::tr("Page cut") : glacier::tr("Page copied"));
    if (action == PageAction::Copy) {
      return;
    }

    action = PageAction::Remove;
  }

  if (action == PageAction::Remove) {
    closePage(m_tabs->currentIndex());
    return;
  }

  if (action == PageAction::Clear && page != nullptr) {
    const int selected = m_tabs->currentIndex();
    m_resetPrompt = std::make_unique<NoticeDialog>();
    m_resetPrompt->askToResetPage(selected + 1, [this, selected] {
      auto* target = currentPage();
      if (target == nullptr || selected != m_tabs->currentIndex()) {
        return;
      }

      record();
      m_image->setPage(nullptr);
      m_extras->setPage(nullptr);
      *target = defaultEventPage();
      syncTabs(selected);
      record();
    });
    return;
  }

  Json added;
  if (action == PageAction::Add) {
    added = defaultEventPage();
  } else if (action == PageAction::Paste) {
    auto data = ::ClipboardManager::instance().get(Kind::EventPage);
    if (!data || !data->is_object()) {
      return;
    }

    added = std::move(*data);
  } else {
    return;
  }

  auto pages = pageController();
  if (!pages.canInsert()) {
    return;
  }

  m_image->setPage(nullptr);
  m_extras->setPage(nullptr);
  const int index = pages.insertAfter(m_tabs->currentIndex(), std::move(added));
  if (index >= 0) {
    syncTabs(index);
  } else {
    showPage();
  }
}

void EventDialog::closePage(int index) {
  auto pages = pageController();
  if (!pages.canRemove() || index < 0 || index >= pages.count()) {
    return;
  }

  m_image->setPage(nullptr);
  m_extras->setPage(nullptr);
  const int selected = pages.remove(index, m_tabs->currentIndex());
  if (selected >= 0) {
    syncTabs(selected);
  } else {
    showPage();
  }
}

void EventDialog::movePage(int from, int to) {
  auto pages = pageController();
  m_image->setPage(nullptr);
  m_extras->setPage(nullptr);
  if (pages.move(from, to)) {
    for (int i = std::min(from, to); i <= std::max(from, to); ++i) {
      m_tabs->setTabText(i, pages.title(i));
    }
  }

  showPage();
}

void EventDialog::record() {
  const int page = m_tabs->currentIndex();
  if (!m_history.empty()) {
    if (m_history[m_revision].event == m_draft) {
      m_history[m_revision].page = page;
      return;
    }

    m_history.resize(m_revision + 1);
  }

  if (m_history.size() == 128) {
    m_history.pop_front();
  }

  m_history.push_back({m_draft, page});
  m_revision = m_history.size() - 1;
}

void EventDialog::restore(bool redo) {
  if (redo ? m_revision + 1 >= m_history.size() : m_revision == 0) {
    return;
  }

  m_revision = redo ? m_revision + 1 : m_revision - 1;
  const auto& revision = m_history[m_revision];
  auto* focused = glacier::FocusChain(*m_form).current();
  m_pendingPopup = nullptr;
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_extras->setPage(nullptr);
  m_image->setPage(nullptr);
  m_draft = revision.event;
  for (const auto* id : {"name", "note"}) {
    m_form->setValue(id, text(m_draft, id));
  }

  syncTabs(revision.page);
  if (focused && std::ranges::contains(glacier::FocusChain(*m_form).tabStops(), focused)) {
    focused->setFocused(true);
  }

  m_status->setText(redo ? glacier::tr("Redo") : glacier::tr("Undo"));
}

void EventDialog::save(bool close) {
  record();
  if (close) {
    accept();
  } else {
    applied.emit();
  }
}

void EventDialog::setDetached(bool detached) {
  if (m_detached == detached) {
    return;
  }

  m_detached = detached;
  setResizable(!m_detached);
  m_bounds = {};
  m_detach->setText(detached ? glacier::tr("Reattach") : glacier::tr("Pop Out"));
}

void EventDialog::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (!isOpen()) {
    return;
  }

  using enum glacier::render::InputEventType;
  m_pointer.update(event);
  if (m_bounds != viewport || m_rtl != isRightToLeft()) {
    layoutForm(viewport);
  }

  if (m_locale) {
    m_locale->handle(event, viewport);
    if (!m_locale->isOpen()) {
      m_locale.reset();
    }

    return;
  }

  if (m_resetPrompt) {
    m_resetPrompt->handle(event, viewport);
    if (!m_resetPrompt->isOpen()) {
      m_resetPrompt.reset();
    }

    return;
  }

  if (m_image->pickerOpen()) {
    m_image->handle(event);
    return;
  }

  if (m_extras->pickerOpen()) {
    m_extras->handle(event);
    return;
  }

  if (m_commandDialog.isOpen()) {
    m_commandDialog.handle(event, viewport);
    return;
  }

  if (handleContextMenu(event, viewport) || handleSplit(event)) {
    return;
  }

  if ((event.type != MouseDown || m_viewport->geometry().contains({event.x, event.y})) && handleViewScrollBars(event, {m_commands})) {
    return;
  }

  if (m_commands->handleFold(event)) {
    return;
  }

  if (m_commands->isFocused() && (event.type == KeyLeft || event.type == KeyRight)) {
    const auto selected = m_commands->selectedRow();
    if (selected >= 0 && selected < int(m_visibleCommands.size())) {
      const int row = m_visibleCommands[selected];
      auto* page = currentPage();
      if (page && EventCommandEditor((*page)["list"]).foldEnd(row) > row && m_folded.contains(row) == (event.type == KeyRight)) {
        m_commands->foldRequested.emit(selected);
      }
    }

    return;
  }

  if (m_commands->isFocused() && (event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd)) {
    const int last = m_commands->rowCount() - 1;
    if (last >= 0) {
      const int index = event.type == KeyHome ? 0 : event.type == KeyEnd ? last : m_commands->adjacentRow(event.type == KeyUp ? -1 : 1);
      selectCommand(glacier::util::clamp(index, 0, last), event.shift, event.control);
    }

    return;
  }

  if (m_commands->isFocused() && (event.type == KeyDelete || event.type == KeyEnter)) {
    commandAction(event.type == KeyDelete ? "Delete" : "Edit");
    return;
  }

  // Record the previous input, including edits made by child dialogs.
  if (event.type != MouseMove && event.type != MouseLeave) {
    record();
  }

  if (event.type == KeyCopy || event.type == KeyCut || event.type == KeyPaste) {
    if (m_tabs->isFocused()) {
      changePage(event.type == KeyCopy ? PageAction::Copy : event.type == KeyCut ? PageAction::Cut : PageAction::Paste);
      return;
    }

    if (m_commands->isFocused()) {
      commandAction(event.type == KeyCopy ? "Copy" : event.type == KeyCut ? "Cut" : "Paste");
      return;
    }
  }

  if (m_tabs->isFocused() && event.type == KeyDelete && !event.control) {
    changePage(PageAction::Clear);
    return;
  }

  if (event.type == KeyUndo || event.type == KeyRedo) {
    restore(event.type == KeyRedo);
    return;
  }

  for (const auto& choice : CHOICES) {
    auto* combo = static_cast<glacier::ComboBox*>(m_form->widget(choice.key));
    if (combo->handlePopupEvent(event)) {
      return;
    }
  }

  const glacier::Vec2 point{event.x, event.y};

  if (event.type == MouseDown && event.button == 1 && m_tabs->geometry().contains(point) && m_viewport->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
  }

  if ((event.type != MouseDown || m_viewport->geometry().contains(point)) && m_tabs->handleEvent(event)) {
    return;
  }

  if ((event.type != MouseDown || (m_settings->isVisible() && m_settings->geometry().contains(point))) && (m_image->handle(event) || m_extras->handle(event))) {
    return;
  }

  if (event.type == KeyEscape) {
    if (m_form->handleEvent(event)) {
      return;
    }

    reject();
    return;
  }

  if (!m_detached && handleMove(event, viewport)) {
    layoutForm(viewport);
    return;
  }

  if (event.type == MouseWheel) {
    const auto pointer = m_pointer.position;
    if (!m_viewport->geometry().contains(pointer)) {
      return;
    }

    if (event.control && m_commands->geometry().contains(pointer)) {
      auto font = m_commandFont;
      font.pointSize = glacier::util::clamp(font.pointSize + event.y, 8.f, 32.f);
      if (font.pointSize != m_commandFont.pointSize) {
        setCommandFont(font);
      }

      return;
    }

    if (m_settings->isVisible() && m_settings->geometry().contains(pointer)) {
      if (!m_extras->handleWheel(event.y, pointer)) {
        m_settings->handleWheel(event.y, pointer);
      }
    } else if (m_contents->isVisible()) {
      m_commands->handleWheel(event.y, pointer);
    }

    return;
  }

  if (event.type == MouseMove) {
    m_commands->handleMouseMove(point);
  }

  for (auto* button : {m_resetPage, m_detach, m_buttons.at(0), m_buttons.at(1), m_buttons.at(2)}) {
    if (handleButton(*button, event)) {
      return;
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    if (!m_viewport->geometry().contains(point)) {
      return;
    }

    if (const int visual = m_commands->rowAt(point); visual >= 0 && visual < int(m_visibleCommands.size())) {
      glacier::FocusChain(*m_form).handleEvent(event);
      selectCommand(visual, event.shift, event.control, event.alt);
      if (event.clicks >= 2 && !event.alt && !event.shift && !event.control) {
        commandAction("Edit");
      }

      return;
    }

    if (auto* combo = dynamic_cast<glacier::ComboBox*>(m_form->widgetAt(point)); combo && combo->isEnabled()) {
      glacier::FocusChain(*m_form).handleEvent(event);
      m_pendingPopup = combo;
      return;
    }
  }

  if (event.type == KeyEnter || event.type == KeySpace) {
    if (auto* combo = dynamic_cast<glacier::ComboBox*>(glacier::FocusChain(*m_form).current())) {
      m_pendingPopup = combo;
      return;
    }
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter) {
    save(true);
  }
}

void EventDialog::layoutForm(glacier::Rect viewport) {
  m_bounds = viewport;
  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    m_split->handleMouseUp();
    m_split->setWidgets(m_rtl ? m_contents : m_settings, m_rtl ? m_settings : m_contents);
    m_pageMenu.closeMenus();
    m_commandMenu.closeMenus();
  }

  m_pageMenu.setLayoutDirection(layoutDirection());
  m_commandMenu.setLayoutDirection(layoutDirection());
  if (m_detached) {
    m_shell->setGeometry(viewport);
  } else {
    layoutIn(viewport, {.width = 1090, .height = 850});
    m_shell->setGeometry(contentsRect());
  }
  m_viewport->setGeometry(m_area->geometry());
  m_form->setGeometry(m_viewport->geometry());
  const float arrows = 2.F * m_tabs->scrollButtonRect(false).width;
  m_tabs->setScrollButtonsVisible(m_tabs->sizeHint().width - arrows > m_tabs->geometry().width);
  layoutPanes();
  m_footer.layout(m_buttonRow->geometry(), m_buttons, {m_resetPage, m_detach});
}

void EventDialog::layoutPanes() {
  const float width = m_split->geometry().width - m_split->handleRect().width;
  if (width <= 0) {
    return;
  }

  constexpr float minimumSettings = 314.F;
  constexpr float minimumCommands = 270.F;
  const float available = glacier::util::max(width - minimumCommands, width * .5F);
  const float desired = glacier::util::clamp(m_settingsWidth, glacier::util::min(minimumSettings, available), available);
  m_split->setRatio(m_rtl ? 1.F - (desired / width) : desired / width);

  if (!m_contents->isVisible()) {
    return;
  }

  constexpr int gap = 4;
  constexpr int rowHeight = 30;
  float widest = 0;
  for (const auto& child : m_commandButtons->children()) {
    if (const auto* button = dynamic_cast<const glacier::Widget*>(child.get())) {
      widest = glacier::util::max(widest, button->sizeHint().width);
    }
  }

  const int count = static_cast<int>(m_commandButtons->children().size());
  const auto space = m_contents->contentsRect().width;
  const int fit = static_cast<int>((space + gap) / (widest + gap));
  const int columns = fit >= count ? count : glacier::util::clamp(fit, 2, 4);
  if (m_columns == columns || count == 0) {
    return;
  }

  m_columns = columns;
  auto* grid = m_commandButtons->setLayout<glacier::GridLayout>();
  grid->setMargins({});
  grid->setSpacing(gap);
  int index = 0;
  for (const auto& child : m_commandButtons->children()) {
    if (auto* button = dynamic_cast<glacier::Widget*>(child.get())) {
      grid->addWidget(button, index / columns, index % columns);
      ++index;
    }
  }

  for (int column = 0; column < columns; ++column) {
    grid->setColumnStretch(column, 1);
  }

  const int rows = (count + columns - 1) / columns;
  m_commandButtons->setFixedHeight(static_cast<float>((rows * (rowHeight + gap)) - gap));
  m_contents->setGeometry(m_contents->geometry());
}

bool EventDialog::handleSplit(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  const auto point = m_pointer.position;
  if (event.type == MouseDown && event.button == 1 && m_split->handleMouseDown(point)) {
    layoutPanes();
    return true;
  }

  if (m_split->isDragging()) {
    if (event.type == MouseUp || event.type == FocusLost || event.type == KeyEscape || (event.type == MouseMove && event.leftButtonHeld == false)) {
      m_split->handleMouseUp();
    } else if (event.type == MouseMove) {
      m_split->handleMouseMove(point);
      m_settingsWidth = m_settings->geometry().width;
      layoutPanes();
    }

    return event.type != FocusLost;
  }

  if (event.type == MouseMove || event.type == MouseLeave) {
    m_split->handleMouseMove(point);
  }

  return false;
}

void EventDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  m_form->widget("cmdPaste")->setEnabled(::ClipboardManager::instance().has(Kind::EventCommand));
  const auto viewport = renderer.currentClipRect();
  layoutForm(viewport);
  setModifiedTitle(*this, modified());
  if (m_detached) {
    renderer.drawRectFilled(viewport, theme.palette.surface);
    m_shell->render(renderer, theme);
  } else {
    renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3F));
    glacier::Dialog::render(renderer, theme);
  }

  m_pageMenu.renderOpenPopup(renderer, theme);
  m_commandMenu.renderOpenPopup(renderer, theme);
  m_extras->renderPopups(renderer, theme);
  m_image->renderPopups(renderer, theme);
  m_commandDialog.render(renderer, theme);
  if (m_locale) {
    m_locale->setLayoutDirection(layoutDirection());
    m_locale->render(renderer, theme);
    return;
  }

  if (m_resetPrompt) {
    m_resetPrompt->render(renderer, theme);
    return;
  }

  if (auto* combo = std::exchange(m_pendingPopup, nullptr)) {
    combo->showPopup(renderer);
  }

  for (const auto& choice : CHOICES) {
    auto* combo = static_cast<glacier::ComboBox*>(m_form->widget(choice.key));
    combo->pollPopupEvents();
    combo->renderPopup(renderer, theme);
  }
}
} // namespace editor
