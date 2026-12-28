#include "Editor/Map/EventPageExtras.hpp"
#include "Database/Database.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/String.hpp"
#include "glacier/util/Utilities.hpp"
#include <format>
#include <utility>

#if ORE_COMPILE_LAYOUTS
#include "Editor/Map/EventPageExtras.ui.hpp"
#else
#include "glacier/core/Resource.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
// Switches share a catalogue. Self switch letters use their own combo.
constexpr std::array CATALOGUE{0, 0, 1, -1, 2, 3};
constexpr std::array BLANKS{"switch1Blank", "switch2Blank", "variableBlank", "selfSwitchBlank", "itemBlank", "actorBlank"};
constexpr std::array VALID{"switch1Valid", "switch2Valid", "variableValid", "selfSwitchValid", "itemValid", "actorValid"};
constexpr std::array KEYS{"switch1Id", "switch2Id", "variableId", "selfSwitchCh", "itemId", "actorId"};

template <class T>
T read(const Json& data, const char* key, T fallback) {
  const auto it = data.find(key);
  if (it == data.end()) {
    return fallback;
  }

  if constexpr (std::is_same_v<T, int>) {
    if (it->is_number_integer()) {
      return it->get<int>();
    }
  } else if constexpr (std::is_same_v<T, bool>) {
    if (it->is_boolean()) {
      return it->get<bool>();
    }
  } else if (it->is_string()) {
    return it->get<T>();
  }

  return fallback;
}
} // namespace

EventPageExtras::EventPageExtras(glacier::Widget* parent)
: glacier::Widget(parent) {
  setEnabled(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  m_form->factory().registerType<EllipsisButton>("EllipsisButton", "Input", "PushButton");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  const bool loaded = m_form->load(glacier::generated::EVENT_PAGE_EXTRAS, diagnostics);
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/EventPageExtras.json");
  const bool loaded = bytes && m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics);
#endif
  if (!loaded) {
    diagnostics.error("{}", glacier::tr("Could not load the event conditions form"));
    return;
  }
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "EventPageExtras");
#endif

  m_picker.accepted.connect([this] {
    if (!m_page) {
      return;
    }

    m_selected[m_active] = m_picker.selectedId();
    (*m_page)["conditions"][KEYS[m_active]] = m_selected[m_active];
    updateName(m_active);
  });

  m_self = dynamic_cast<glacier::ComboBox*>(m_form->widget("selfSwitchCh"));
  m_value = dynamic_cast<glacier::SpinBox*>(m_form->widget("variableValue"));
  m_threshold = m_form->widget("threshold");
  m_thresholdBlank = dynamic_cast<glacier::LineEdit*>(m_form->widget("thresholdBlank"));
  if (!m_self || !m_value || !m_threshold || !m_thresholdBlank) {
    return;
  }

  m_threshold->setSizePolicy(glacier::SizePolicy::ignored());
  m_thresholdBlank->setSizePolicy(glacier::SizePolicy::ignored());
  m_value->setSizePolicy(glacier::SizePolicy::ignored());
  m_value->valueChanged.connect([this](int value) {
    if (m_page) {
      (*m_page)["conditions"]["variableValue"] = value;
    }
  });

  m_self->setItems({"A", "B", "C", "D"});
  m_self->setSizePolicy(glacier::SizePolicy::ignored());
  m_self->currentIndexChanged.connect([this](int) {
    if (m_page) {
      (*m_page)["conditions"]["selfSwitchCh"] = m_self->currentText();
    }
  });

  for (size_t i = 0; i < KEYS.size(); ++i) {
    auto* group = m_groups[i] = dynamic_cast<glacier::HeaderedGroupBox*>(m_form->widget(VALID[i]));
    m_blank[i] = dynamic_cast<glacier::LineEdit*>(m_form->widget(BLANKS[i]));
    if (!group || !m_blank[i]) {
      return;
    }

    group->setSizePolicy(glacier::SizePolicy::ignored());
    m_blank[i]->setSizePolicy(glacier::SizePolicy::ignored());
    group->setInlineHeaderWidth(126);
    if (i != 3) {
      auto* button = m_ids[i] = dynamic_cast<EllipsisButton*>(m_form->widget(KEYS[i]));
      if (!button) {
        return;
      }

      button->setSizePolicy(glacier::SizePolicy::ignored());
      button->clicked.connect([this, i] {
        if (!m_page || !m_groups[i]->isChecked()) {
          return;
        }

        m_active = i;
        openPicker(m_picker, CATALOGUE[i], m_selected[i], std::string(m_groups[i]->title()));
      });
    }

    group->toggled.connect([this, i](bool enabled) {
      if (m_page) {
        (*m_page)["conditions"][VALID[i]] = enabled;
      }

      refresh(i);
    });

    refresh(i);
  }

  m_ready = true;
}

void EventPageExtras::openPicker(ObjectPicker& picker, size_t index, int selected, std::string title) {
  auto objects = m_objects[index];
  ObjectPicker::Commit commit;
  // Preserve unresolved references without turning them into new database entries.
  if (index < m_edits.size() && m_edits[index] && (objects.empty() || objects.contains(selected))) {
    commit = [this, index](const auto& before, const auto& after) {
      if (!m_edits[index](before, after)) {
        return false;
      }

      m_objects[index] = after;
      for (size_t field = 0; field < CATALOGUE.size(); ++field) {
        if (CATALOGUE[field] == int(index)) {
          updateName(field);
        }
      }

      return true;
    };
  } else {
    objects.try_emplace(selected, std::string{});
  }

  int limit = ObjectPicker::NAME_LIMIT;
  if (const auto* database = Database::instance(); commit && database != nullptr) {
    limit = ObjectLimits(database->basePath / "data").maximum(index == 0 ? "switches" : "variables", limit);
  }

  picker.open(std::move(title), std::move(objects), selected, m_grouped, std::move(commit), limit);
}

void EventPageExtras::openControlPicker(ObjectPicker& picker, int selected, bool variable) {
  openPicker(picker, variable ? 1 : 0, selected, variable ? glacier::tr("Variables") : glacier::tr("Switches"));
}

std::string EventPageExtras::controlLabel(int id, bool variable) const {
  const auto& objects = m_objects[variable ? 1 : 0];
  const auto it = objects.find(id);
  return it == objects.end() || it->second.empty() ? std::format("{:04}", id) : std::format("{:04}  {}", id, it->second);
}

void EventPageExtras::refreshObjects(const NameProvider& provider) {
  for (auto& objects : m_objects) {
    objects.clear();
  }

  if (const auto* db = Database::instance()) {
    const auto labels = [this](size_t index, const std::vector<std::string>& names) {
      for (size_t id = 1; id < names.size(); ++id) {
        m_objects[index].emplace(int(id), names[id]);
      }
    };

    const auto records = [this](size_t index, const auto& entries) {
      for (const auto& entry : entries) {
        if (entry.isValid() && entry.id() > 0) {
          m_objects[index].emplace(entry.id(), entry.name());
        }
      }
    };

    if (db->system) {
      labels(0, db->system->switches());
      labels(1, db->system->variables());
    }

    if (db->items) {
      records(2, db->items->items());
    }

    if (db->actors) {
      records(3, db->actors->actorList());
    }
  }

  for (size_t i = 0; i < m_edits.size(); ++i) {
    m_edits[i] = provider ? provider(i == 1, m_objects[i]) : ObjectPicker::Commit{};
  }

  if (m_page) {
    for (size_t i = 0; i < m_ids.size(); ++i) {
      if (m_ids[i]) {
        updateName(i);
      }
    }
  }
}

void EventPageExtras::updateName(size_t i) {
  const auto& objects = m_objects[CATALOGUE[i]];
  const auto it = objects.find(m_selected[i]);
  const auto id = std::format("{:04}", m_selected[i]);
  m_ids[i]->setText(it == objects.end() || it->second.empty() ? id : id + "  " + it->second);
}

void EventPageExtras::refresh(size_t i) {
  const bool blank = m_hide && !m_groups[i]->isChecked();
  m_blank[i]->setVisible(blank);
  if (i == 3) {
    m_self->setVisible(!blank);
  } else {
    m_ids[i]->setVisible(!blank);
  }

  if (i == 2) {
    m_thresholdBlank->setVisible(blank);
    m_value->setVisible(!blank);
  }

  m_groups[i]->setGeometry(m_groups[i]->geometry());
}

void EventPageExtras::setHideDisabledValues(bool hide) {
  m_hide = hide;
  if (!m_ready) {
    return;
  }

  for (size_t i = 0; i < KEYS.size(); ++i) {
    refresh(i);
  }
}

void EventPageExtras::setPage(Json* page) {
  if (!m_ready) {
    return;
  }

  m_picker.setOpen(false);
  m_page = nullptr;
  m_self->hidePopup();

  setEnabled(page && page->is_object());
  if (!page || !page->is_object()) {
    return;
  }

  const Json empty;
  const auto& conditions = page->contains("conditions") ? page->at("conditions") : empty;
  if (!conditions.is_null() && !conditions.is_object()) {
    setEnabled(false);
    return;
  }

  for (size_t i = 0; i < KEYS.size(); ++i) {
    m_groups[i]->setChecked(read(conditions, VALID[i], false));
    if (m_ids[i]) {
      m_selected[i] = read(conditions, KEYS[i], 1);
      updateName(i);
    }

    refresh(i);
  }

  const auto letter = read(conditions, "selfSwitchCh", std::string("A"));
  m_self->setCurrentIndex(letter.empty() ? 0 : glacier::util::clamp(letter[0] - 'A', 0, 3));
  m_value->setValue(read(conditions, "variableValue", 0));
  m_page = page;
}

void EventPageExtras::setGeometry(const glacier::Rect& r) {
  glacier::Widget::setGeometry(r);
  m_form->setGeometry(r);
}

bool EventPageExtras::handleWheel(float delta, glacier::Vec2 pointer) {
  return isEnabled() && isVisible() && m_value->handleWheel(delta, pointer);
}

bool EventPageExtras::handle(const glacier::render::InputEvent& e) {
  if (m_picker.handle(e)) {
    return true;
  }

  if (!isEnabled()) {
    return false;
  }

  if (m_self->handlePopupEvent(e)) {
    return true;
  }

  // JsonLayout dispatches the click on release.
  if (e.type == glacier::render::InputEventType::MouseMove && m_value->isEnabled() && m_value->isVisible()) {
    m_value->handleMouseMove({e.x, e.y});
  }

  return false;
}

void EventPageExtras::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  m_picker.render(renderer, theme);
  if (m_ready) {
    m_self->pollPopupEvents();
    m_self->renderPopup(renderer, theme);
  }
}
} // namespace editor
