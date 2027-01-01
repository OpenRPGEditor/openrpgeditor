#include "Editor/Database/MappingEditor.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/ImportMappings.hpp"
#include "Editor/Database/MappingController.hpp"
#include "Editor/Database/RecordForm.hpp"
#include "Editor/Map/Commands/CommandMenu.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ProjectMappings.ui.hpp"
#endif
#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace editor {

namespace {
constexpr std::array TABS{trNoop("Variables"), trNoop("Switches"), trNoop("Common Events"), trNoop("LCF Import")};
constexpr std::array MARKERS{"marker0", "marker1", "marker2", "marker3", "marker4", "marker5"};
using Controller = MappingController;

} // namespace

MappingEditor::MappingEditor(DatabasePages& pages)
: m_controller(pages)
, m_form(*this) {
#if ORE_COMPILE_LAYOUTS
  if (!m_form.load("ProjectMappings", &glacier::generated::PROJECT_MAPPINGS)) {
    return;
  }
#else
  if (!m_form.load("ProjectMappings", nullptr)) {
    return;
  }
#endif
  m_form.layout->setVisible(true);
  m_tabs = m_form.get<glacier::TabWidget>("mappingTabs");
  m_importTabs = m_form.get<glacier::TabWidget>("importTabs");
  m_table = m_form.table("mappingList");
  for (auto title : TABS) {
    m_tabs->addTab(glacier::tr(title));
  }

  for (const auto& group : imports::GROUPS) {
    m_importTabs->addTab(glacier::tr(group.title));
  }

  m_tabs->setScrollButtonsVisible(true);
  m_importTabs->setScrollButtonsVisible(true);
  m_tabs->currentChanged.connect([this](int tab) {
    if (!m_sync) {
      changeTab(tab);
    }
  });

  m_importTabs->currentChanged.connect([this](int) {
    if (!m_sync && m_tab == Controller::IMPORT_TAB) {
      rebuild();
    }
  });

  m_table->setColumnsResizable(true);
  m_table->rowSelected.connect([this](int row) {
    if (!m_sync) {
      select(row);
    }
  });

  m_form.edit("entryName")->textChanged.connect([this](std::string_view value) {
    if (!m_sync) {
      rename(value);
    }
  });

  auto* menu = m_markerMenu.addMenu("");
  for (const auto* id : MARKERS) {
    auto* button = m_form.button(id);
    auto* choice = menu->emplaceChild<glacier::Action>(std::string(button->text()));
    choice->triggered.connect([this, choice](bool) {
      chooseMarker(choice->text());
    });

    menu->addAction(choice);

    button->clicked.connect([this, button] {
      auto* edit = m_form.edit("entryName");
      if (edit->isEnabled()) {
        edit->setText(std::string(edit->text()) + std::string(button->text()));
      }
    });
  }

  auto* maximum = m_form.spin("maximum");
  maximum->setRange(1, std::numeric_limits<int>::max());
  maximum->valueChanged.connect([this](int) {
    m_controller.cancelResize();
  });

  for (auto id : {"sourceId", "targetId"}) {
    m_form.spin(id)->setRange(0, std::numeric_limits<int>::max());
  }

  m_form.button("resize")->clicked.connect([this] {
    resizeList();
  });

  m_form.button("newMapping")->clicked.connect([this] {
    m_table->setSelectedRow(-1);
    select(-1);
  });

  m_form.button("applyMapping")->clicked.connect([this] {
    editMapping(false);
  });

  m_form.button("deleteMapping")->clicked.connect([this] {
    editMapping(true);
  });
}

void MappingEditor::filter(std::string_view text, bool byName) {
  m_controller.filter(text, byName);
}

void MappingEditor::message(std::string value) {
  m_form.get<glacier::Label>("message")->setText(std::move(value));
}

void MappingEditor::changeTab(int tab) {
  if (tab < 0 || std::cmp_greater_equal(tab, TABS.size()) || !m_controller.active()) {
    return;
  }

  if (!m_controller.open(tab)) {
    m_sync = true;
    m_tabs->setCurrentIndex(m_tab);
    m_sync = false;
    message(m_controller.error());
    return;
  }

  m_tab = tab;
  fileChanged.emit();
  rebuild();
}

void MappingEditor::refresh() {
  if (m_tabs == nullptr || !m_controller.active()) {
    return;
  }

  m_form.layout->widget("formatHelp")->setToolTip(glacier::tr("Update ranges and references without game constants manually."));
  for (const auto* id : MARKERS) {
    m_form.button(id)->setToolTip(glacier::tr("Click to append this marker. Right-click to choose a different marker."));
  }

  m_tab = m_controller.tabForDocument(m_tab);
  m_sync = true;
  m_tabs->setCurrentIndex(m_tab);
  for (int i = 0; i < int(TABS.size()); ++i) {
    m_tabs->setTabText(i, glacier::tr(TABS[i]));
  }

  for (int i = 0; i < int(imports::GROUPS.size()); ++i) {
    m_importTabs->setTabText(i, glacier::tr(imports::GROUPS[i].title));
  }

  m_sync = false;
  rebuild();
}

void MappingEditor::rebuild(const Controller::Entry* preferred) {
  m_markerMenu.closeMenus();
  m_help.cancel();
  const bool importing = m_tab == Controller::IMPORT_TAB;
  const auto& group = imports::GROUPS.at(static_cast<std::size_t>(m_importTabs->currentIndex()));
  m_sync = true;
  m_table->clearRows();
  for (auto id : {"importTabs", "newMapping", "applyMapping", "deleteMapping"}) {
    m_form.layout->widget(id)->setVisible(importing);
  }

  m_form.layout->widget("names")->setVisible(!importing);
  m_form.layout->widget("sizeRow")->setVisible(m_tab < Controller::EVENT_TAB);
  m_form.layout->widget("ids")->setVisible(importing && group.mapping.catalogue != nullptr);
  m_form.layout->widget("files")->setVisible(importing && group.mapping.catalogue == nullptr);
  if (!importing) {
    m_table->setHeaders({glacier::tr("ID"), glacier::tr("Name")});
    m_table->setFirstColumnWidth(92);
    if (m_tab < Controller::EVENT_TAB) {
      auto* maximum = m_form.spin("maximum");
      maximum->setRange(1, m_controller.ceiling(m_tab));
      maximum->setValue(m_controller.maximum(m_tab));
    }
  } else if (group.mapping.catalogue != nullptr) {
    m_table->setHeaders({glacier::tr("Source ID"), glacier::tr("Target ID"), glacier::tr("Name")});
    m_table->setFirstColumnWidth(140);
    m_table->setColumnWidth(1, 140);
  } else {
    m_table->setHeaders({glacier::tr("Source"), glacier::tr("Target")});
    m_table->setFirstColumnWidth(0);
    m_table->setColumnWidth(1, 0);
  }

  const int row = m_controller.rebuild(m_tab, static_cast<std::size_t>(m_importTabs->currentIndex()), preferred, [this](std::vector<std::string> columns) {
    m_table->addRow(std::move(columns));
  });
  m_table->setSelectedRow(row);
  if (row >= 0) {
    m_table->scrollToRow(row);
  }

  m_sync = false;
  select(m_table->selectedRow());
  setGeometry(geometry());
}

void MappingEditor::select(int row) {
  m_sync = true;
  m_controller.select(row);
  const auto* item = m_controller.entry(row);
  const bool valid = item != nullptr;
  message(m_table->rowCount() == 1 ? glacier::tr("1 entry") : glacier::trFormat("{} entries", m_table->rowCount()));
  if (m_tab != Controller::IMPORT_TAB) {
    auto* name = m_form.edit("entryName");
    name->setEnabled(valid);
    name->setText(valid ? std::string(m_table->cellText(row, 1)) : "");
    for (const auto* id : MARKERS) {
      m_form.button(id)->setEnabled(valid);
    }
  } else {
    const auto& group = imports::GROUPS.at(static_cast<std::size_t>(m_importTabs->currentIndex()));
    m_form.button("deleteMapping")->setEnabled(valid);
    const auto entry = valid ? *item : Controller::Entry{};
    if (group.mapping.catalogue != nullptr) {
      m_form.spin("sourceId")->setValue(entry.sourceId);
      m_form.spin("targetId")->setValue(entry.targetId);
    } else {
      m_form.edit("sourceName")->setText(entry.sourceName);
      m_form.edit("targetName")->setText(entry.targetName);
    }
  }

  m_sync = false;
}

bool MappingEditor::applied(Controller::Result result) {
  switch (result) {
  case Controller::Result::Applied:
    return true;
  case Controller::Result::Confirm:
    message(glacier::trFormat("Entries after {} will be removed. Click Change Maximum again to confirm.", m_form.spin("maximum")->value()));
    break;
  case Controller::Result::LimitExceeded:
    message(glacier::tr("This exceeds the project’s object limit."));
    break;
  case Controller::Result::DuplicateId:
    message(glacier::tr("Source ID already mapped."));
    break;
  case Controller::Result::InvalidName:
    message(glacier::tr("Enter a unique source name."));
    break;
  case Controller::Result::Stale:
    refresh();
    message(glacier::tr("The mapping changed. Review the updated entry and try again."));
    break;
  case Controller::Result::Failed:
    message(m_controller.error());
    break;
  }

  return false;
}

void MappingEditor::rename(std::string_view name) {
  const int row = m_table->selectedRow();
  const auto* entry = m_controller.entry(row);
  if (m_tab >= Controller::IMPORT_TAB || entry == nullptr) {
    return;
  }

  if (applied(m_controller.rename(m_tab, entry->sourceId, m_table->cellText(row, 1), name))) {
    m_table->setCellText(row, 1, std::string(name));
  }
}

void MappingEditor::resizeList() {
  if (applied(m_controller.resize(m_tab, m_form.spin("maximum")->value()))) {
    rebuild();
  }
}

void MappingEditor::editMapping(bool remove) {
  if (m_tab != Controller::IMPORT_TAB) {
    return;
  }

  const auto& group = imports::GROUPS.at(static_cast<std::size_t>(m_importTabs->currentIndex()));
  const int row = m_table->selectedRow();
  const auto* original = m_controller.entry(row);
  if (remove && original == nullptr) {
    return;
  }

  const Controller::Entry entry{
      .sourceId = m_form.spin("sourceId")->value(),
      .targetId = m_form.spin("targetId")->value(),
      .sourceName = std::string(m_form.edit("sourceName")->text()),
      .targetName = std::string(m_form.edit("targetName")->text()),
  };

  const auto* replacement = remove ? nullptr : &entry;
  if (applied(m_controller.edit(group, original, replacement))) {
    rebuild(replacement);
  }
}

void MappingEditor::chooseMarker(std::string_view symbol) {
  if (m_markerTarget == nullptr || !m_markerTarget->isEnabled()) {
    return;
  }

  // Keep all six symbols available for direct insertion.
  for (const auto* id : MARKERS) {
    auto* button = m_form.button(id);
    if (button->text() == symbol && button != m_markerTarget) {
      button->setText(std::string(m_markerTarget->text()));
      m_markerTarget->setText(std::string(symbol));
      break;
    }
  }
}

void MappingEditor::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible() || m_tabs == nullptr) {
    return;
  }

  glacier::Widget::render(renderer, theme);
  if (m_markerMenu.openMenuIndex() >= 0) {
    m_markerMenu.renderOpenPopup(renderer, theme);
  } else {
    m_help.track(*m_form.layout);
    m_help.render(renderer, theme, geometry());
  }
}

void MappingEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  m_form.layout->setGeometry(rect);
}

bool MappingEditor::handle(const glacier::render::InputEvent& e, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || m_tabs == nullptr || !m_controller.active()) {
    return false;
  }

  m_help.handleEvent(e);
  if (CommandMenu::dispatch(m_markerMenu, e)) {
    return true;
  }

  if (e.type == MouseDown || e.type == MouseMove || e.type == MouseUp) {
    m_pointer = {e.x, e.y};
  }

  if ((e.type == MouseDown || e.type == MouseWheel) && !viewport.contains(m_pointer)) {
    return false;
  }

  if (m_tab != Controller::IMPORT_TAB && ((e.type == MouseDown && e.button == 3) || e.type == KeyMenu)) {
    for (const auto* id : MARKERS) {
      auto* button = m_form.button(id);
      if (button->isEnabled() && (e.type == KeyMenu ? button->isFocused() : button->geometry().contains(m_pointer))) {
        m_markerTarget = button;
        m_markerMenu.setLayoutDirection(layoutDirection());
        CommandMenu::popup(m_markerMenu, e, button->geometry(), viewport);
        return true;
      }
    }
  }

  if (m_tabs->handleEvent(e) || (m_tab == Controller::IMPORT_TAB && m_importTabs->handleEvent(e)) || m_form.tableInput(*m_table, e, m_pointer)) {
    return true;
  }

  if (m_tab == Controller::IMPORT_TAB && e.type == KeyEnter) {
    auto* current = glacier::FocusChain(*m_form.layout).current();
    if (auto* spin = dynamic_cast<glacier::SpinBox*>(current)) {
      // The spin box owns the typed digits until it processes Enter.
      spin->handleEvent(e);
    } else if (current != m_table && current != m_form.edit("sourceName") && current != m_form.edit("targetName")) {
      return m_form.handle(e, m_pointer);
    }

    editMapping(false);
    return true;
  }

  if (m_tab == Controller::IMPORT_TAB && m_table->isFocused() && e.type == KeyDelete) {
    editMapping(true);
    return true;
  }

  return m_form.handle(e, m_pointer);
}
} // namespace editor
