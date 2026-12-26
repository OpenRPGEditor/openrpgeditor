#include "Editor/Database/MappingEditor.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/ImportMappings.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ProjectMappings.ui.hpp"
#endif
#include <algorithm>
#include <cctype>

namespace editor {
using glacier::tr;
using glacier::trFormat;

namespace {
constexpr std::array TABS{trNoop("Variables"), trNoop("Switches"), trNoop("Common Events"), trNoop("LCF Import")};
constexpr std::array CATALOGUES{"variables", "switches", "commonEvents"};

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

  m_form.spin("maximum")->setRange(1, 5000);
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

void MappingEditor::rebuild() {
  m_pendingSize = 0;
  const bool importing = m_tab == 3;
  const auto& group = imports::GROUPS[m_importTabs->currentIndex()];
  m_sync = true;
  int row = m_table->selectedRow();
  m_table->clearRows();
  m_keys.clear();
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
    auto names = m_pages.constantNames(CATALOGUES[m_tab]);
    for (auto& [id, name] : names) {
      const auto label = std::format("#{:04}", id);
      if (!matches(m_byName ? name : label + " " + name, m_filter)) {
        continue;
      }

      m_rows.push_back(id);
      m_table->addRow({label, name});
    }

    if (m_tab < 2) {
      auto count = record::field(m_pages.document(), CATALOGUES[m_tab]).size();
      m_form.spin("maximum")->setValue(count > 1 ? int(count - 1) : 1);
      m_form.button("resize")->setEnabled(count <= 5001);
    }
  } else {
    const auto& entries = record::field(m_pages.document(), group.key);
    if (group.catalogue) {
      auto names = m_pages.constantNames(group.catalogue);
      m_table->setHeaders({glacier::tr("Source ID"), glacier::tr("Target ID"), glacier::tr("Name")});
      m_table->setFirstColumnWidth(140);
      m_table->setColumnWidth(1, 140);
      for (int i = 0; i < int(entries.size()); ++i) {
        auto& item = entries[i];
        int id = record::number(item[1]);
        auto label = id ? names.contains(id) ? names.at(id) : glacier::tr("Missing target") : glacier::tr("Unassigned");
        auto source = std::to_string(record::number(item[0])), target = std::to_string(id);
        if (!matches(m_byName ? label : label + " " + source + " " + target, m_filter)) {
          continue;
        }

        m_rows.push_back(i);
        m_table->addRow({source, target, label});
      }
    } else {
      m_table->setHeaders({glacier::tr("Source"), glacier::tr("Target")});
      m_table->setFirstColumnWidth(0);
      m_table->setColumnWidth(1, 0);
      for (auto& [key, value] : entries.items()) {
        auto label = value.get<std::string>();
        if (!matches(key + " " + label, m_filter)) {
          continue;
        }

        m_keys.push_back(key);
        m_table->addRow({key, label});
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
    const auto& group = imports::GROUPS[m_importTabs->currentIndex()];
    m_form.button("deleteMapping")->setEnabled(valid);
    if (group.catalogue) {
      auto& entries = record::field(m_pages.document(), group.key);
      m_form.spin("sourceId")->setValue(valid ? record::number(entries[m_rows[row]][0]) : 1);
      m_form.spin("targetId")->setValue(valid ? record::number(entries[m_rows[row]][1]) : 0);
    } else {
      m_form.edit("sourceName")->setText(valid ? m_keys[row] : "");
      m_form.edit("targetName")->setText(valid ? std::string(m_table->cellText(row, 1)) : "");
    }
  }

  m_sync = false;
}

void MappingEditor::rename(std::string_view name) {
  int row = m_table->selectedRow();
  if (m_tab >= 3 || row < 0 || size_t(row) >= m_rows.size() || m_pages.category() != 17) {
    return;
  }

  int id = m_rows[row];
  auto path = m_tab == 2 ? std::format("/{}/name", id) : std::format("/{}/{}", CATALOGUES[m_tab], id);
  if (m_pages.set(path, std::string(name))) {
    m_table->setCellText(row, 1, std::string(name));
  } else {
    message(m_pages.error());
  }
}

void MappingEditor::resizeList() {
  if (m_tab >= 2 || m_pages.category() != 17) {
    return;
  }

  const auto key = CATALOGUES[m_tab];
  auto list = record::field(m_pages.document(), key);
  if (list.is_null()) {
    list = record::Json::array();
  }

  if (!list.is_array()) {
    return;
  }

  const auto size = size_t(m_form.spin("maximum")->value()) + 1;
  if (list.size() > size) {
    if (m_pendingSize != size) {
      m_pendingSize = size;
      message(glacier::trFormat("Entries after {} will be removed. Click Change Maximum again to confirm.", size - 1));
      return;
    }

    list.erase(list.begin() + size, list.end());
  }

  while (list.size() < size) {
    list.push_back("");
  }

  if (m_pages.set(std::format("/{}", key), std::move(list))) {
    rebuild();
  } else {
    message(m_pages.error());
  }
}

void MappingEditor::editMapping(bool remove) {
  if (m_tab != 3 || m_pages.category() != 17 || m_pages.file().filename() != extensionFiles::MAPPINGS) {
    return;
  }

  const auto& group = imports::GROUPS[m_importTabs->currentIndex()];
  auto entries = record::field(m_pages.document(), group.key);
  int row = m_table->selectedRow();
  bool valid = row >= 0 && row < m_table->rowCount();
  if (remove && !valid) {
    return;
  }

  if (group.catalogue) {
    int index = valid ? m_rows[row] : -1;
    int source = m_form.spin("sourceId")->value(), target = m_form.spin("targetId")->value();
    if (entries.is_null()) {
      entries = record::Json::array();
    }

    if (remove) {
      entries.erase(entries.begin() + index);
    } else {
      for (int i = 0; i < int(entries.size()); ++i) {
        if (i != index && entries[i][0] == source) {
          message(glacier::tr("Source ID already mapped."));
          return;
        }
      }

      if (valid) {
        entries[index] = record::Json::array({source, target});
      } else {
        entries.push_back(record::Json::array({source, target}));
      }
    }
  } else {
    if (entries.is_null()) {
      entries = record::Json::object();
    }

    auto key = std::string(m_form.edit("sourceName")->text());
    if (valid) {
      entries.erase(m_keys[row]);
    }

    if (!remove) {
      if (key.empty() || entries.contains(key)) {
        message(glacier::tr("Enter a unique source name."));
        return;
      }

      entries[key] = std::string(m_form.edit("targetName")->text());
    }
  }

  if (m_pages.set(std::format("/{}", group.key), std::move(entries))) {
    rebuild();
  } else {
    message(m_pages.error());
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
