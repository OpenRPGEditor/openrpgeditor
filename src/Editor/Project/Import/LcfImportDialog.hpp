#ifndef ORE_LCF_IMPORT_DIALOG_HPP
#define ORE_LCF_IMPORT_DIALOG_HPP

#include "Editor/App/ViewInput.hpp"
#include "Editor/Project/Import/LcfImport.hpp"
#include "Editor/Project/Import/LcfProject.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace glacier {
class ComboBox;
class JsonLayout;
class Label;
class LineEdit;
class PushButton;
class RadioButton;
class SpinBox;
class TabWidget;
class TableView;
class TextEdit;
class Widget;
} // namespace glacier

namespace editor {
class LcfImportDialog final : public glacier::Dialog {
public:
  using Json = LcfImport::Json;

  struct Destination {
    bool mz{};
    int mapId{};
    int eventId{};
    Json map;
    Json mappings;
    std::function<const Json*()> commonEvents;
    // Return an error if the target changed since review.
    std::function<std::string(const LcfImport::Request&, const LcfImport::Change&)> commit;
  };

  LcfImportDialog();
  bool open(Destination destination);
  void layout(glacier::Rect viewport);
  void handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  [[nodiscard]] bool common() const;
  [[nodiscard]] bool showTargets() const;
  void reset();
  void load();
  void showSources();
  void selectSource(int row);
  void selectEvent(int row);
  void showCommands();
  void showDestinations();
  void update();
  void submit();
  void message(std::string text);
  [[nodiscard]] LcfImport::Request request() const;

  struct Review {
    LcfImport::Request request;
    LcfImport::Change change;
  };

  std::optional<Review> m_review;
  Destination m_destination;
  LcfProject m_source;
  std::vector<int> m_sourceIds;
  std::vector<int> m_targetIds;
  glacier::FileDialog m_picker;
  glacier::JsonLayout* m_form{};
  glacier::ScopedConnection m_commandFont;
  glacier::PushButton* m_browse{};
  glacier::LineEdit* m_folder{};
  glacier::PushButton* m_load{};
  glacier::RadioButton* m_maker2000{};
  glacier::RadioButton* m_maker2003{};
  glacier::LineEdit* m_encoding{};
  glacier::TabWidget* m_tabs{};
  glacier::TableView* m_sources{};
  glacier::Widget* m_eventPanel{};
  glacier::TableView* m_events{};
  glacier::SpinBox* m_page{};
  glacier::TableView* m_commands{};
  glacier::Widget* m_modes{};
  glacier::RadioButton* m_all{};
  glacier::RadioButton* m_event{};
  glacier::RadioButton* m_append{};
  glacier::RadioButton* m_commandsOnly{};
  glacier::Label* m_destinationLabel{};
  glacier::ComboBox* m_target{};
  glacier::Label* m_targetLabel{};
  glacier::SpinBox* m_targetPage{};
  glacier::TextEdit* m_status{};
  glacier::Widget* m_footer{};
  glacier::DialogButtonBox m_box;
  glacier::DialogButtonBox::Buttons m_buttons{};
  ViewPointer m_pointer;
  bool m_ready{};
  bool m_syncing{};
  bool m_browsing{};
};
} // namespace editor

#endif // ORE_LCF_IMPORT_DIALOG_HPP
