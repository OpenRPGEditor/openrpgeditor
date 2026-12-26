#pragma once
#include "Editor/App/ModifiedTitle.hpp"

#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/Glacier.hpp"

#include <functional>
#include <nlohmann/json.hpp>

namespace editor {
class PluginCommandDialog final : public glacier::Dialog {
public:
  using Json = nlohmann::ordered_json;
  using OpenEditor = std::function<bool(const Json&, ore::script::PluginUi&)>;

  PluginCommandDialog()
  : Dialog("") {
    setOpen(false);
    m_form = emplaceChild<ore::script::PluginUi>();
    m_status = emplaceChild<glacier::Label>();
    m_buttons[0] = emplaceChild<glacier::PushButton>();
    m_buttons[1] = emplaceChild<glacier::PushButton>();
    m_standard = emplaceChild<glacier::PushButton>();
    m_standard->setObjectName("standardEditor");
    m_buttons[0]->setObjectName("applyCommand");
    m_buttons[1]->setObjectName("cancelCommand");
    m_buttons[0]->clicked.connect([this] {
      save();
    });

    m_buttons[1]->clicked.connect([this] {
      reject();
    });

    m_standard->clicked.connect([this] {
      reject();
      standardRequested.emit();
    });

    m_translation = glacier::translations().changed.connectScoped([this] {
      if (isOpen()) {
        translate();
      }
    });

    finished.connect([this](glacier::DialogCode) {
      if (m_pressed) {
        m_pressed->setPressed(false);
      }

      m_pressed = nullptr;
      m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
    });
  }

  bool open(const Json& command, const OpenEditor& editor) {
    if (!editor || !editor(command, *m_form)) {
      return false;
    }

    m_command = command;
    m_initialValues.clear();
    auto& view = m_form->view();
    for (auto* input : glacier::FocusChain(view).tabStops()) {
      const auto id = input->objectName();
      if (!id.empty()) {
        m_initialValues.emplace_back(std::string(id), view.value(id));
      }
    }

    translate();
    m_status->setVisible(false);
    m_footer.refresh();
    setOpen(true);
    for (auto* button : {m_standard, m_buttons[0], m_buttons[1]}) {
      button->setFocused(false);
    }

    glacier::FocusChain(*this).handleEvent({.type = glacier::render::InputEventType::KeyTab});
    return true;
  }

  [[nodiscard]] const Json& command() const {
    return m_command;
  }

  glacier::Signal<> standardRequested;

  void handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
    using enum glacier::render::InputEventType;
    if (event.type == KeyEscape) {
      reject();
      return;
    }

    if (handleMove(event, viewport)) {
      return;
    }

    glacier::FocusChain focus(*this);
    if (event.type == KeyTab) {
      focus.handleEvent(event);
      return;
    }

    const glacier::Vec2 point{event.x, event.y};
    for (auto* button : {m_standard, m_buttons[0], m_buttons[1]}) {
      const bool hit = button->geometry().contains(point);
      if (event.type == MouseMove || event.type == MouseLeave) {
        button->setHovered(event.type == MouseMove && hit);
      }

      if (event.type == MouseDown && event.button == 1 && hit) {
        focus.handleEvent(event);
        m_pressed = button;
        button->setPressed(true);
        return;
      }

      if ((event.type == KeyEnter || event.type == KeySpace) && button->isFocused()) {
        button->click();
        return;
      }
    }

    if (m_pressed && (event.type == MouseUp || event.type == FocusLost)) {
      auto* button = std::exchange(m_pressed, nullptr);
      button->setPressed(false);
      if (event.type == MouseUp && event.button == 1 && button->geometry().contains(point)) {
        button->click();
      }

      return;
    }

    if (event.type == MouseDown || event.type == FocusLost) {
      for (auto* button : {m_standard, m_buttons[0], m_buttons[1]}) {
        button->setFocused(false);
      }
    }

    if (!m_form->handleEvent(event) && event.type == KeyEnter) {
      save();
    }
  }

  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    if (!isOpen()) {
      return;
    }

    const auto& metrics = renderer.window().displayMetrics();
    const glacier::Rect viewport{0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()};
    const auto size = m_form->view().sizeHint();
    constexpr float padding = 12;
    constexpr float gap = 8;
    const auto buttons = m_footer.metrics();
    const float footer = glacier::util::max(buttons.height, 32.f);
    const float width = m_standard->sizeHint().width + 2 * (buttons.spacing + glacier::util::max(buttons.width, m_buttons[1]->sizeHint().width));
    const float message = m_status->isVisible() ? m_status->sizeHint().height + gap : 0;
    layoutIn(viewport,
             {glacier::util::max(width, glacier::util::max(size.width, 400.f)) + 2 * padding, TITLE_BAR_HEIGHT + 2 * padding + glacier::util::max(size.height, 40.f) + gap + message + footer});
    const auto area = contentsRect().inset(glacier::Margins::uniform(padding));
    const float y = area.bottom() - footer;
    m_form->setGeometry({area.x, area.y, area.width, glacier::util::max(0.f, y - gap - message - area.y)});
    if (m_status->isVisible()) {
      m_status->setGeometry({area.x, y - message, area.width, message - gap});
    }

    m_footer.layout({area.x, y, area.width, footer}, m_buttons, {m_standard});
    renderer.drawRectFilled(viewport, glacier::Color::fromHex(0, .3f));
    const bool modified = std::ranges::any_of(m_initialValues, [&](const auto& field) {
      return m_form->view().value(field.first) != field.second;
    });

    setModifiedTitle(*this, modified);
    glacier::Dialog::render(renderer, theme);
  }

private:
  void translate() {
    setTitle(glacier::tr("Plugin Command"));
    m_standard->setText(glacier::tr("Standard Editor"));
    m_buttons[0]->setText(glacier::tr("OK"));
    m_buttons[1]->setText(glacier::tr("Cancel"));
    m_status->setText(glacier::tr("Check the command arguments and try again."));
  }

  void save() {
    if (m_form->applyCommandEditor(m_command)) {
      accept();
      return;
    }

    if (m_form->diagnostics().hasErrors()) {
      reject();
      standardRequested.emit();
      return;
    }

    m_status->setVisible(true);
  }

  Json m_command;
  std::vector<std::pair<std::string, std::string>> m_initialValues;
  ore::script::PluginUi* m_form{};
  glacier::Label* m_status{};
  glacier::PushButton* m_standard{};
  glacier::PushButton* m_pressed{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
