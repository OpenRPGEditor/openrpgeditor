#include "Editor/Map/Commands/ShowTextForm.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/Commands/ShowTextForm.ui.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>

namespace editor {
ShowTextForm::ShowTextForm(glacier::Widget* parent)
: glacier::Widget(parent) {
  auto* layout = setLayout<glacier::VBoxLayout>();
  layout->setMargins({});
  auto* content = emplaceChild<glacier::JsonLayout>();
  layout->addWidget(content);
  content->factory().registerType<CheckerboardButton>("CheckerboardButton", "Images", "PushButton");
  FormBindings form(*content, "ShowTextForm");
  if (!form.load<glacier::generated::SHOW_TEXT_FORM>()) {
    return;
  }

  form.bind(m_face, "face");
  form.bind(m_index, "faceIndex");
  form.bind(m_dialogue, "dialogue");
  form.bind(m_speakerRow, "speakerRow");
  form.bind(m_speaker, "speaker");
  form.bind(m_background, "background");
  form.bind(m_position, "position");
  form.bind(m_preview, "preview");
  form.bind(m_stage, "stage");
  if (!form.valid()) {
    return;
  }

  m_ready = true;
  for (auto* field : std::array<glacier::Widget*, 3>{m_dialogue, m_speaker, m_face}) {
    field->setSizePolicy(glacier::SizePolicy::ignored());
  }

  m_index->setRange(0, 7);
  m_index->setToolTip(glacier::tr("Face index (0–7)"));
  m_face->clicked.connect([this] {
    faceRequested.emit();
  });

  m_index->valueChanged.connect([this](int index) {
    if (!m_loading) {
      m_parameters[1] = index;
      updateFace();
      changed.emit();
    }
  });

  m_speaker->textChanged.connect([this](std::string_view name) {
    if (!m_loading) {
      m_parameters[4] = std::string(name);
      changed.emit();
    }
  });

  m_dialogue->textChanged.connect([this](std::string_view) {
    if (!m_loading) {
      changed.emit();
    }
  });

  for (auto* control : {m_background, m_position}) {
    control->currentIndexChanged.connect([this, control](int index) {
      if (!m_loading && index >= 0) {
        m_parameters[control == m_background ? 2 : 3] = index;
        changed.emit();
      }
    });
  }

  m_preview->clicked.connect([this] {
    m_pages = 1 + int(std::ranges::count(text(), '\n')) / 4;
    previewPage(m_page + 1 < m_pages ? m_page + 1 : -1);
  });
}

void ShowTextForm::reset(std::string text) {
  hidePopups();
  m_loading = true;
  m_original = std::move(text);
  m_dialogue->setText(m_original);
  m_loading = false;
  previewPage(-1);
}

void ShowTextForm::load(const nlohmann::ordered_json& parameters, bool mz) {
  m_parameters = parameters;
  m_loading = true;
  m_index->setValue(parameters[1].get<int>());
  m_speakerRow->setVisible(mz || parameters.size() > 4);
  m_speaker->setText(parameters.size() > 4 ? parameters[4].get<std::string>() : std::string{});
  m_loading = false;
  updateFace();
  previewPage(-1);
  translate();
}

void ShowTextForm::translate() {
  m_loading = true;
  m_background->setItems({glacier::tr("Window"), glacier::tr("Dim"), glacier::tr("Transparent")});
  m_position->setItems({glacier::tr("Top"), glacier::tr("Middle"), glacier::tr("Bottom")});
  m_background->setCurrentIndex(m_parameters[2].get<int>());
  m_position->setCurrentIndex(m_parameters[3].get<int>());
  m_loading = false;
  previewPage(m_page);
}

void ShowTextForm::setFace(std::string name, int index) {
  m_loading = true;
  m_parameters[0] = std::move(name);
  m_index->setValue(index);
  m_parameters[1] = m_index->value();
  m_loading = false;
  updateFace();
  changed.emit();
}

void ShowTextForm::updateFace() {
  const auto& name = m_parameters[0].get_ref<const std::string&>();
  const int index = m_index->value();
  const auto image = name.empty() ? glacier::Image{} : ResourceManager::instance()->loadFaceImage(name);
  m_face->setImage(image, {float(index % 4) / 4, float(index / 4) / 2, .25f, .5f});
  m_face->setToolTip(name.empty() ? glacier::tr("Select a face") : name);
}

void ShowTextForm::previewPage(int page) {
  m_page = page;
  m_dialogue->setVisible(page < 0);
  m_stage->setVisible(page >= 0);
  m_preview->setText(page < 0 ? glacier::tr("Preview…") : page + 1 < m_pages ? glacier::tr("Next Page") : glacier::tr("Edit"));
}

bool ShowTextForm::multiplePages() const {
  return std::ranges::count(text(), '\n') >= 4;
}

void ShowTextForm::focusText() {
  m_dialogue->setFocused(true);
}

bool ShowTextForm::handlePopup(const glacier::render::InputEvent& event) {
  return m_background->handlePopupEvent(event) || m_position->handlePopupEvent(event);
}

void ShowTextForm::hidePopups() {
  m_background->hidePopup();
  m_position->hidePopup();
}

void ShowTextForm::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  glacier::Widget::render(renderer, theme);
  if (m_page < 0 || !isVisible()) {
    return;
  }

  const auto& bounds = m_stage->geometry();
  if (bounds.width <= 16 || bounds.height <= 16) {
    return;
  }

  const auto& colors = theme.palette;
  const auto name = m_speakerRow->isVisible() ? m_speaker->text() : std::string_view{};
  const bool rtl = m_speakerRow->isVisible() && glacier::TextShaper::detectDirection(text()) == glacier::TextDirection::RightToLeft;
  const auto lineHeight = renderer.measureText("Mg").height + 5;
  const float nameHeight = name.empty() ? 0.F : lineHeight + 8;
  const float height = glacier::util::min(bounds.height, 4 * lineHeight + 16);
  const float space = glacier::util::max(0.F, bounds.height - height - nameHeight);
  const int position = m_position->currentIndex();
  const float top = bounds.y + (space * static_cast<float>(position) / 2) + (position == 0 ? 0.F : nameHeight);
  const glacier::Rect box{.x = bounds.x, .y = top, .width = bounds.width, .height = height};
  renderer.pushClipRect(bounds);
  if (!name.empty()) {
    const float width = glacier::util::min(bounds.width, renderer.measureText(name).width + 16);
    const glacier::Rect label{.x = rtl ? box.right() - width : box.x, .y = position == 0 ? box.bottom() : box.y - nameHeight, .width = width, .height = nameHeight};
    renderer.drawRect(label, colors.surface, colors.border, 6);
    renderer.drawText({.x = label.x + 8, .y = label.y + 6}, name, colors.textPrimary);
  }

  if (m_background->currentIndex() == 0) {
    renderer.drawRect(box, colors.surface, colors.border, 6);
  } else if (m_background->currentIndex() == 1) {
    renderer.drawRectFilled(box, glacier::Color::fromHex(0, .7f), 6);
  }

  auto content = box.inset(glacier::Margins::uniform(8));
  if (!m_face->image().isNull()) {
    const float side = glacier::util::min(content.height, content.width / 3);
    renderer.drawImageRegion({.x = rtl ? content.right() - side : content.x, .y = content.y, .width = side, .height = side}, m_face->image(), m_face->source(), 1.F);
    const float offset = side + 8;
    content.width -= offset;
    if (!rtl) {
      content.x += offset;
    }
  }

  renderer.pushClipRect(content);
  auto lines = text();
  for (int row = 0; row < (m_page + 1) * 4; ++row) {
    auto end = lines.find('\n');
    if (row >= m_page * 4) {
      const auto line = lines.substr(0, end);
      const float left = rtl ? content.right() - renderer.measureText(line).width : content.x;
      renderer.drawText({.x = left, .y = content.y + (static_cast<float>(row % 4) * lineHeight)}, line, m_background->currentIndex() == 1 ? glacier::Color::fromHex(0xffffff) : colors.textPrimary);
    }

    if (end == std::string_view::npos) {
      break;
    }

    lines.remove_prefix(end + 1);
  }

  renderer.popClipRect();
  renderer.popClipRect();
}

void ShowTextForm::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  for (auto* combo : {m_background, m_position}) {
    combo->pollPopupEvents();
    combo->renderPopup(renderer, theme);
  }
}
} // namespace editor
