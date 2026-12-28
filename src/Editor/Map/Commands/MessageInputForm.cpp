#include "Editor/Map/Commands/MessageInputForm.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Map/Commands/MessageInputForm.ui.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"

namespace editor {
namespace {
using Json = nlohmann::ordered_json;

bool supports(int code, const Json& args) {
  if (!args.is_array() || args.size() < 2) {
    return false;
  }

  auto number = [&](size_t i, int low, int high) {
    return i >= args.size() || (args[i].is_number_integer() && args[i] >= low && args[i] <= high);
  };

  if (code == 103 || code == 104) {
    return number(0, 1, ObjectLimits::UNLIMITED) && number(1, 1, code == 103 ? 8 : 4);
  }

  return code == 102 && args[0].is_array() && args[0].size() <= 6 &&
         std::ranges::all_of(args[0],
                             [](const Json& value) {
                               return value.is_string();
                             }) &&
         number(1, -2, 5) && number(2, -1, 5) && number(3, 0, 2) && number(4, 0, 2);
}
} // namespace

MessageInputForm::MessageInputForm(glacier::Widget* parent)
: glacier::Widget(parent) {
  auto* layout = setLayout<glacier::VBoxLayout>();
  layout->setMargins({});
  m_form = emplaceChild<glacier::JsonLayout>();
  layout->addWidget(m_form);
  m_form->factory().registerType<EllipsisButton>("EllipsisButton", "Buttons", "PushButton");
  FormBindings form(*m_form, "MessageInputForm");
  if (!form.load<glacier::generated::MESSAGE_INPUT_FORM>()) {
    return;
  }

  form.bind(m_group, "choiceGroup");
  form.bind(m_options, "choiceOptions");
  form.bind(m_result, "result");
  form.bind(m_digitsGroup, "digitsGroup");
  form.bind(m_itemGroup, "itemGroup");
  for (size_t i = 0; i < m_choices.size(); ++i) {
    form.bind(m_choices[i], std::format("choice{}", i));
  }

  form.bind(m_background, "choiceBackground");
  form.bind(m_position, "choicePosition");
  form.bind(m_default, "choiceDefault");
  form.bind(m_cancel, "choiceCancel");
  form.bind(m_itemType, "itemType");
  form.bind(m_id, "resultId");
  form.bind(m_digits, "digits");
  form.bind(m_pick, "storeIn");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  m_menus = {m_background, m_position, m_default, m_cancel, m_itemType};
  m_id->setRange(1, ObjectLimits::UNLIMITED);
  m_digits->setRange(1, 8);
  translate();
  auto notify = [this](auto) {
    store();
  };

  for (auto* choice : m_choices) {
    choice->textChanged.connect(notify);
  }

  for (auto* menu : m_menus) {
    menu->currentIndexChanged.connect(notify);
  }

  m_digits->valueChanged.connect(notify);
  m_id->valueChanged.connect(notify);
  m_pick->clicked.connect([this] {
    if (m_source) {
      m_source->openControlPicker(m_picker, m_id->value(), true);
    }
  });

  m_picker.accepted.connect([this] {
    m_id->setValue(m_picker.selectedId());
  });

  m_picker.finished.connect([this](glacier::DialogCode) {
    updateName();
  });
}

void MessageInputForm::translate() {
  const bool previous = m_loading;
  m_loading = true;
  auto set = [](glacier::ComboBox* field, std::vector<std::string> items) {
    const int index = field->currentIndex();
    field->setItems(std::move(items));
    field->setCurrentIndex(index < 0 ? 0 : index);
  };

  set(m_background, {glacier::tr("Window"), glacier::tr("Dim"), glacier::tr("Transparent")});
  set(m_position, {glacier::tr("Left"), glacier::tr("Middle"), glacier::tr("Right")});
  set(m_itemType, {glacier::tr("Regular Item"), glacier::tr("Key Item"), glacier::tr("Hidden Item A"), glacier::tr("Hidden Item B")});
  std::vector<std::string> defaults{glacier::tr("None")}, cancel{glacier::tr("Branch"), glacier::tr("Disallow")};
  for (size_t i = 0; i < m_choices.size(); ++i) {
    defaults.push_back(glacier::trFormat("Choice #{}", i + 1));
    cancel.push_back(defaults.back());
  }

  set(m_default, std::move(defaults));
  set(m_cancel, std::move(cancel));
  m_loading = previous;
}

bool MessageInputForm::load(int code, const Json& args, EventPageExtras* source) {
  if (!supports(code, args)) {
    return false;
  }

  m_loading = true;
  m_code = code;
  m_source = source;
  m_parameters = args;
  m_group->setVisible(code == 102);
  m_options->setVisible(code == 102);
  m_result->setVisible(code != 102);
  m_digitsGroup->setVisible(code == 103);
  m_itemGroup->setVisible(code == 104);
  if (code == 102) {
    for (size_t i = 0; i < m_choices.size(); ++i) {
      m_choices[i]->setText(i < args[0].size() ? args[0][i].get<std::string>() : std::string{});
    }

    m_cancel->setCurrentIndex(args[1].get<int>() + 2);
    m_default->setCurrentIndex(args.size() > 2 ? args[2].get<int>() + 1 : 1);
    m_position->setCurrentIndex(args.size() > 3 ? args[3].get<int>() : 2);
    m_background->setCurrentIndex(args.size() > 4 ? args[4].get<int>() : 0);
  } else {
    m_id->setValue(args[0].get<int>());
    m_id->setVisible(!m_source);
    m_pick->setVisible(m_source != nullptr);
    updateName();
    if (code == 103) {
      m_digits->setValue(args[1].get<int>());
    } else {
      m_itemType->setCurrentIndex(args[1].get<int>() - 1);
    }
  }

  m_loading = false;
  return true;
}

void MessageInputForm::updateName() {
  if (m_source) {
    m_pick->setText(m_source->controlLabel(m_id->value(), true));
  }
}

void MessageInputForm::focusCurrent() {
  if (m_code == 102) {
    m_choices[0]->setFocused(true);
  } else if (m_source) {
    m_pick->setFocused(true);
  } else {
    m_id->setFocused(true);
  }
}

void MessageInputForm::store() {
  if (m_loading) {
    return;
  }

  if (m_code == 102) {
    // Slot numbers identify branch bodies. Keep gaps visible and require them to be filled before accepting.
    Json labels = Json::array();
    for (auto* choice : m_choices) {
      labels.push_back(std::string(choice->text()));
    }

    while (!labels.empty() && labels.back() == "") {
      labels.erase(labels.size() - 1);
    }

    m_parameters[0] = std::move(labels);
    m_parameters[1] = m_cancel->currentIndex() - 2;
    // librpgm may have omitted the trailing default settings.
    const int position = m_position->currentIndex(), background = m_background->currentIndex(), preferred = m_default->currentIndex() - 1;
    if (m_parameters.size() > 2 || preferred != 0 || position != 2 || background != 0) {
      m_parameters[2] = preferred;
    }

    if (m_parameters.size() > 3 || position != 2 || background != 0) {
      m_parameters[3] = position;
    }

    if (m_parameters.size() > 4 || background != 0) {
      m_parameters[4] = background;
    }
  } else {
    m_parameters[0] = m_id->value();
    m_parameters[1] = m_code == 103 ? m_digits->value() : m_itemType->currentIndex() + 1;
    updateName();
  }

  changed.emit();
}

std::string_view MessageInputForm::error() const {
  if (m_code != 102) {
    return {};
  }

  const auto& labels = m_parameters[0];
  if (labels.empty() || std::ranges::any_of(labels, [](const Json& label) {
        return label == "";
      })) {
    return trNoop("Enter consecutive choices starting with #1.");
  }

  const int count = int(labels.size());
  if (m_default->currentIndex() - 1 >= count || m_cancel->currentIndex() - 2 >= count) {
    return trNoop("Select a default and cancel option that match the choices.");
  }

  return {};
}

void MessageInputForm::hidePopups() {
  for (auto* menu : m_menus) {
    menu->hidePopup();
  }

  if (m_picker.isOpen()) {
    m_picker.reject();
  }
}

bool MessageInputForm::handle(const glacier::render::InputEvent& event) {
  if (m_picker.handle(event)) {
    return true;
  }

  for (auto* menu : m_menus) {
    if (menu->handlePopupEvent(event)) {
      return true;
    }
  }

  using enum glacier::render::InputEventType;
  if (m_code == 102 && (event.type == TextInput || event.type == KeyBackspace)) {
    return m_form->handleEvent(event);
  }

  return false;
}

void MessageInputForm::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  for (auto* menu : m_menus) {
    menu->pollPopupEvents();
    menu->renderPopup(renderer, theme);
  }

  m_picker.render(renderer, theme);
}
} // namespace editor
