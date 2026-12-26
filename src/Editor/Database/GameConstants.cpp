#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/App/Translation.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/GameConstantExports.hpp"
#include "Editor/Database/GameConstants.hpp"
#include "glacier/Glacier.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/GameConstants.ui.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include <algorithm>
#include <cctype>
#include <format>
#include <set>

namespace editor {
struct GameConstants::Impl {
  using Json = DatabasePages::Json;

  struct Entry {
    int id;
    size_t offset;
    std::string alias;
  };

  DatabasePages& pages;
  glacier::JsonLayout* form;
  glacier::TabWidget* tabs{};
  glacier::TableView* table{};
  glacier::LineEdit* alias{};
  std::vector<Entry> rows;
  std::map<int, std::string> names;
  bool adding{};
  bool updating{};
  bool byName{};
  std::string query;
  glacier::Vec2 pointer{};
  glacier::ScopedConnection translation;

  template <class T>
  T* get(std::string_view id) const {
    return dynamic_cast<T*>(form->widget(id));
  }

  const constants::Group& group() const {
    return constants::GROUPS[tabs->currentIndex()];
  }

  void status(std::string text) {
    get<glacier::Label>("summary")->setText(std::move(text));
  }

  explicit Impl(GameConstants& owner, DatabasePages& data)
  : pages(data)
  , form(owner.emplaceChild<glacier::JsonLayout>()) {
    glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
    if (!form->load(glacier::generated::GAME_CONSTANTS, diagnostics)) {
      return;
    }
#else
    const auto bytes = glacier::Resource::read(":/assets/layouts/GameConstants.json");
    if (!bytes || !form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
      return;
    }
#endif
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*form, "GameConstants");
#endif
    tabs = get<glacier::TabWidget>("sections");
    table = get<glacier::TableView>("entries");
    alias = get<glacier::LineEdit>("alias");
    for (const auto& item : constants::GROUPS) {
      tabs->addTab(glacier::tr(item.title));
    }

    tabs->setScrollButtonsVisible(true);
    tabs->currentChanged.connect([this](int) {
      refresh();
    });

    table->setColumnsResizable(true);
    table->setFirstColumnWidth(80);
    table->rowSelected.connect([this](int) {
      if (!updating) {
        select();
      }
    });

    get<glacier::CheckBox>("generateJS")->toggled.connect([this](bool on) {
      if (!updating && pages.category() == 15 && !pages.set("/generateJS", on)) {
        status(pages.error());
      }
    });

    get<glacier::PushButton>("generate")->clicked.connect([this] {
      status(pages.generateConstants() ? glacier::tr("Generated Constants.js.") : pages.error());
    });

    get<glacier::PushButton>("save")->clicked.connect([this] {
      status(pages.saveConstants() ? glacier::tr("Saved Constants.json.") : pages.error());
    });

    get<glacier::PushButton>("apply")->clicked.connect([this] {
      commit(false);
    });

    get<glacier::PushButton>("remove")->clicked.connect([this] {
      commit(true);
    });

    get<glacier::PushButton>("add")->clicked.connect([this] {
      adding = !adding;
      rebuild();
    });

    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  const Entry* selected() const {
    const int row = table->selectedRow();
    return row >= 0 && size_t(row) < rows.size() ? &rows[row] : nullptr;
  }

  void select() {
    const auto* entry = selected();
    alias->setEnabled(entry);
    alias->setText(entry ? entry->alias : "");
    get<glacier::PushButton>("apply")->setEnabled(entry);
    get<glacier::PushButton>("remove")->setEnabled(entry && !adding);
  }

  const Json& entries() const {
    static const auto empty = Json::array();
    const auto& doc = pages.document();
    return doc.contains(group().key) ? doc[group().key] : empty;
  }

  void commit(bool remove) {
    const auto* entry = selected();
    if (!entry || pages.category() != 15 || (adding && remove)) {
      return;
    }

    auto list = entries();
    const auto text = alias->text();
    if (remove) {
      if (entry->offset >= list.size()) {
        return;
      }

      list.erase(entry->offset);
    } else {
      if (!constants::validAlias(text)) {
        status(glacier::tr("Use letters A–Z, numbers, underscores or $ in aliases."));
        return;
      }

      for (size_t i = 0; i < list.size(); ++i) {
        if (!adding && i == entry->offset) {
          continue;
        }

        if (list[i][0] == entry->id || list[i][1] == text) {
          status(glacier::tr("This ID or alias is already exported."));
          return;
        }
      }

      if (adding) {
        list.push_back(Json::array({entry->id, std::string(text)}));
      } else if (entry->offset < list.size()) {
        list[entry->offset][1] = std::string(text);
      }
    }

    if (!pages.set(std::format("/{}", group().key), std::move(list))) {
      status(pages.error());
      return;
    }

    adding = false;
    rebuild(remove ? 0 : entry->id);
  }

  void refresh() {
    if (!tabs || pages.category() != 15) {
      return;
    }

    adding = false;
    for (size_t i = 0; i < constants::GROUPS.size(); ++i) {
      tabs->setTabText(i, glacier::tr(constants::GROUPS[i].title));
    }

    names = pages.constantNames(group().key);
    updating = true;
    get<glacier::CheckBox>("generateJS")->setChecked(pages.document().value("generateJS", false));
    table->setHeaders({glacier::tr("ID"), glacier::tr("Name"), glacier::tr("Alias")});
    updating = false;
    rebuild();
  }

  void rebuild(int target = 0) {
    if (!tabs || pages.category() != 15) {
      return;
    }

    updating = true;
    table->clearRows();
    rows.clear();
    int selection = 0;
    const auto append = [&](Entry entry) {
      auto it = names.find(entry.id);
      auto name = it == names.end() ? glacier::tr("Missing record") : it->second;
      const auto matches = [&](std::string_view value) {
        return std::ranges::contains_subrange(value, query, [](unsigned char a, unsigned char b) {
          return std::tolower(a) == std::tolower(b);
        });
      };

      auto number = std::format("{:04}", entry.id);
      if (!query.empty() && !matches(name) && (byName || (!matches(entry.alias) && !matches(number)))) {
        return;
      }

      if (entry.id == target) {
        selection = int(rows.size());
      }

      table->addRow({number, std::move(name), entry.alias});
      rows.push_back(std::move(entry));
    };

    const auto& list = entries();
    std::set<int> used;
    for (size_t i = 0; i < list.size(); ++i) {
      int id = list[i][0].get<int>();
      if (adding) {
        used.insert(id);
      } else {
        append({id, i, list[i][1].get<std::string>()});
      }
    }

    if (adding) {
      for (const auto& [id, name] : names) {
        if (!used.contains(id)) {
          append({id, 0, std::format("{}_{:0{}}", group().fallback, id, group().key == std::string_view("maps") ? 3 : 4)});
        }
      }
    }

    status(adding ? glacier::tr("Select a record and apply its alias to add it.") : glacier::trFormat("Constants.js prefix: {}", group().prefix));
    get<glacier::PushButton>("add")->setText(adding ? glacier::tr("Cancel") : glacier::tr("Add"));
    table->setSelectedRow(rows.empty() ? -1 : selection);
    updating = false;
    select();
  }
};

GameConstants::GameConstants(DatabasePages& pages)
: m(std::make_unique<Impl>(*this, pages)) {}

GameConstants::~GameConstants() = default;

void GameConstants::refresh() {
  m->refresh();
}

void GameConstants::filter(std::string_view text, bool byName) {
  if (m->query == text && m->byName == byName) {
    return;
  }

  m->query = text;
  m->byName = byName;
  m->rebuild();
}

void GameConstants::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  m->form->setGeometry(bounds);
}

bool GameConstants::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || !m->tabs || m->pages.category() != 15) {
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m->pointer = {event.x, event.y};
  }

  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer)) {
    return false;
  }

  auto* table = m->table;
  if (m->tabs->handleEvent(event) || table->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseMove) {
    table->handleMouseMove(m->pointer);
  }

  if (event.type == MouseWheel && table->handleWheel(event.y, m->pointer)) {
    return true;
  }

  if (event.type == MouseDown && event.button == 1 && table->geometry().contains(m->pointer)) {
    bool handled = table->handleClick(m->pointer, event.clicks);
    for (auto* widget : glacier::FocusChain(*m->form).tabStops()) {
      widget->setFocused(widget == (event.clicks > 1 ? static_cast<glacier::Widget*>(m->alias) : table));
    }

    return handled;
  }

  if (event.type == KeyEscape && m->adding) {
    m->adding = false;
    m->rebuild();
    return true;
  }

  if (event.type == KeyEnter && m->alias->isFocused()) {
    m->commit(false);
    return true;
  }

  if (table->isFocused()) {
    if (event.type == KeyDelete && !m->adding) {
      m->commit(true);
      return true;
    }

    if (event.type == KeyUp || event.type == KeyDown) {
      int next = table->selectedRow() + (event.type == KeyUp ? -1 : 1);
      if (next >= 0 && next < table->rowCount()) {
        table->setSelectedRow(next);
      }

      return true;
    }
  }

  return m->form->handleEvent(event);
}

void GameConstants::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (isVisible() && m->tabs && m->pages.category() == 15) {
    m->form->render(renderer, theme);
  }
}
} // namespace editor
