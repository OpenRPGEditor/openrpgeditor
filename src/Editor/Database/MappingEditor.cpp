#include "Editor/Database/MappingEditor.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/ImportMappings.hpp"
#include "Editor/Database/MappingController.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ProjectMappings.ui.hpp"
#endif
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
constexpr std::array TABS{trNoop("Variables"), trNoop("Switches"), trNoop("Common Events"), trNoop("LCF Import")};
using Controller = MappingController;

bool matches(std::string text, std::string_view query) {
  if (query.empty()) {
    return true;
  }

  for (auto& c : text) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }

  return text.contains(query);
}
} // namespace

MappingEditor::MappingEditor(DatabasePages& pages)
: m_pages(pages)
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
    if (!m_sync && m_tab == 3) {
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

  for (int i = 0; i < 6; ++i) {
    auto* button = m_form.button(std::format("marker{}", i));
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
  m_filter = text;
  m_byName = byName;
}

void MappingEditor::message(std::string value) {
  m_form.get<glacier::Label>("message")->setText(std::move(value));
}

void MappingEditor::changeTab(int tab) {
  if (tab < 0 || tab >= int(TABS.size()) || m_pages.category() != 17) {
    return;
  }

  if (!m_pages.selectMapping(tab == 3 ? 17 : tab == 2 ? 11 : 12)) {
    m_sync = true;
    m_tabs->setCurrentIndex(m_tab);
    m_sync = false;
    message(m_pages.error());
    return;
  }

  m_tab = tab;
  fileChanged.emit();
  rebuild();
}

void MappingEditor::refresh() {
  if (!m_tabs || m_pages.category() != 17) {
    return;
  }

  const auto file = m_pages.file().filename();
  if (file == extensionFiles::MAPPINGS) {
    m_tab = 3;
  } else if (file == rpgm::files::COMMON_EVENTS) {
    m_tab = 2;
  } else if (m_tab != 1) {
    m_tab = 0;
  }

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
  m_controller.cancelResize();
  const bool importing = m_tab == 3;
  const auto& group = imports::GROUPS.at(static_cast<std::size_t>(m_importTabs->currentIndex()));
  m_sync = true;
  int row = m_table->selectedRow();
  m_table->clearRows();
  m_entries.clear();
  m_rows.clear();
  for (auto id : {"importTabs", "newMapping", "applyMapping", "deleteMapping"}) {
    m_form.layout->widget(id)->setVisible(importing);
  }

  m_form.layout->widget("names")->setVisible(!importing);
  m_form.layout->widget("sizeRow")->setVisible(m_tab < 2);
  m_form.layout->widget("ids")->setVisible(importing && group.catalogue);
  m_form.layout->widget("files")->setVisible(importing && !group.catalogue);
  if (!importing) {
    m_table->setHeaders({glacier::tr("ID"), glacier::tr("Name")});
    m_table->setFirstColumnWidth(92);
    auto names = m_pages.constantNames(Controller::catalogue(m_tab));
    for (auto& [id, name] : names) {
      const auto label = std::format("#{:04}", id);
      if (!matches(m_byName ? name : label + " " + name, m_filter)) {
        continue;
      }

      m_rows.push_back(id);
      m_table->addRow({label, name});
    }

    if (m_tab < 2) {
      m_form.spin("maximum")->setValue(m_controller.maximum(m_tab));
    }
  } else {
    auto entries = m_controller.imports(group);
    m_entries.reserve(entries.size());
    if (group.catalogue != nullptr) {
      const auto names = m_pages.constantNames(group.catalogue);
      m_table->setHeaders({glacier::tr("Source ID"), glacier::tr("Target ID"), glacier::tr("Name")});
      m_table->setFirstColumnWidth(140);
      m_table->setColumnWidth(1, 140);
      for (auto& entry : entries) {
        const auto found = names.find(entry.targetId);
        auto label = entry.targetId == 0 ? glacier::tr("Unassigned") : glacier::tr("Missing target");
        if (entry.targetId != 0 && found != names.end()) {
          label = found->second;
        }

        const auto source = std::to_string(entry.sourceId);
        const auto target = std::to_string(entry.targetId);
        if (!matches(m_byName ? label : label + " " + source + " " + target, m_filter)) {
          continue;
        }

        if (preferred != nullptr && entry.sourceId == preferred->sourceId) {
          row = m_table->rowCount();
        }

        m_entries.push_back(std::move(entry));
        m_table->addRow({source, target, label});
      }
    } else {
      m_table->setHeaders({glacier::tr("Source"), glacier::tr("Target")});
      m_table->setFirstColumnWidth(0);
      m_table->setColumnWidth(1, 0);
      for (auto& entry : entries) {
        if (!matches(entry.sourceName + " " + entry.targetName, m_filter)) {
          continue;
        }

        if (preferred != nullptr && entry.sourceName == preferred->sourceName) {
          row = m_table->rowCount();
        }

        m_table->addRow({entry.sourceName, entry.targetName});
        m_entries.push_back(std::move(entry));
      }
    }
  }

  m_table->setSelectedRow(m_table->rowCount() ? glacier::util::clamp(row, 0, m_table->rowCount() - 1) : -1);
  m_sync = false;
  select(m_table->selectedRow());
  setGeometry(geometry());
}

void MappingEditor::select(int row) {
  m_sync = true;
  bool valid = row >= 0 && row < m_table->rowCount();
  message(glacier::trFormat("{} entries", m_table->rowCount()));
  if (m_tab != 3) {
    auto* name = m_form.edit("entryName");
    name->setEnabled(valid);
    name->setText(valid ? std::string(m_table->cellText(row, 1)) : "");
    for (int i = 0; i < 6; ++i) {
      m_form.button(std::format("marker{}", i))->setEnabled(valid);
    }
  } else {
    const auto& group = imports::GROUPS.at(static_cast<std::size_t>(m_importTabs->currentIndex()));
    m_form.button("deleteMapping")->setEnabled(valid);
    const auto entry = valid ? m_entries.at(static_cast<std::size_t>(row)) : Controller::Entry{};
    if (group.catalogue != nullptr) {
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
    message(m_pages.error());
    break;
  }

  return false;
}

void MappingEditor::rename(std::string_view name) {
  const int row = m_table->selectedRow();
  if (m_tab >= Controller::IMPORT_TAB || row < 0 || std::cmp_greater_equal(row, m_rows.size())) {
    return;
  }

  const int id = m_rows.at(static_cast<std::size_t>(row));
  if (applied(m_controller.rename(m_tab, id, m_table->cellText(row, 1), name))) {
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
  const auto* original = row >= 0 ? &m_entries.at(static_cast<std::size_t>(row)) : nullptr;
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

void MappingEditor::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  m_form.layout->setGeometry(rect);
}

bool MappingEditor::handle(const glacier::render::InputEvent& e, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || !m_tabs || m_pages.category() != 17) {
    return false;
  }

  if (e.type == MouseDown || e.type == MouseMove || e.type == MouseUp) {
    m_pointer = {e.x, e.y};
  }

  if ((e.type == MouseDown || e.type == MouseWheel) && !viewport.contains(m_pointer)) {
    return false;
  }

  if (m_tabs->handleEvent(e) || (m_tab == 3 && m_importTabs->handleEvent(e)) || m_form.tableInput(*m_table, e, m_pointer)) {
    return true;
  }

  if (m_tab == 3 && e.type == KeyEnter) {
    editMapping(false);
    return true;
  }

  if (m_tab == 3 && m_table->isFocused() && e.type == KeyDelete) {
    editMapping(true);
    return true;
  }

  return m_form.handle(e, m_pointer);
}
} // namespace editor
