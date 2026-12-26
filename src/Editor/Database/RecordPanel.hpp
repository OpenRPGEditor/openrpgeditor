#pragma once

#include "glacier/core/Translation.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <string>
#include <utility>

namespace editor {
class RecordPanel final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "RecordPanel", .category = "Database", .baseClass = "Widget", .customRendering = false};

  RecordPanel() {
    auto* column = setLayout<glacier::VBoxLayout>();
    column->setMargins({});
    column->setSpacing(5);
    m_list = emplaceChild<glacier::TableView>();
    m_list->setSizePolicy(glacier::SizePolicy::ignored());
    m_list->setColumnsResizable(false);
    m_list->setHeaders({glacier::tr("Records")});
    column->addWidget(m_list, 1);

    m_button = emplaceChild<glacier::PushButton>(glacier::tr("Change Maximum…"));
    m_button->setFixedHeight(29);
    column->addWidget(m_button);
  }

  [[nodiscard]] static float columnWidth(float available) {
    return glacier::util::min(glacier::util::max(0.F, available), glacier::util::clamp(available * .18F, 145.F, 230.F));
  }

  void fit(float available) {
    const float width = columnWidth(available);
    if (minimumSize().width != width || maximumSize().width != width) {
      setFixedWidth(width);
    }
  }

  void setTitle(std::string title) {
    m_list->setHeaders({std::move(title)});
    m_button->setText(glacier::tr("Change Maximum…"));
  }

  glacier::TableView* bind(std::string name) {
    m_button->setObjectName(name + "Maximum");
    m_list->setObjectName(std::move(name));
    return m_list;
  }

  [[nodiscard]] glacier::PushButton* maximumButton() const {
    return m_button;
  }

private:
  glacier::TableView* m_list;
  glacier::PushButton* m_button;
};
} // namespace editor
