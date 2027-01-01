#ifndef ORE_EDITOR_MAP_REFERENCE_SEARCH_DIALOG_HPP
#define ORE_EDITOR_MAP_REFERENCE_SEARCH_DIALOG_HPP

#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include "Database/SearchResult.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/ReferenceSearchSource.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
class ReferenceSearchDialog final : public glacier::Dialog {
public:
  ReferenceSearchDialog();

  void setSource(const Project& project, const MapState& canvas, ReferenceSearchSource::StagedMap staged = {}, ReferenceSearchSource::StagedDatabase database = {}) {
    close();
    m_source.emplace(project, canvas, std::move(staged), std::move(database));
  }

  void open();
  void close();

  void setGroupedObjects(bool grouped) {
    m_grouped = grouped;
  }

  // Managed project scans are incremental. layout() pumps them each frame.
  [[nodiscard]] bool searching() const {
    return m_searching;
  }

  void advanceSearch();
  void cancelSearch();
  bool search(SearchType type, int id);
  bool search(SearchType type, std::string_view text);
  bool handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Rect area);
  void layout(glacier::Rect area);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

  glacier::Signal<const SearchResult&> navigate;

private:
  enum class Kind : std::uint8_t {
    All,
    Event,
    Command,
    Common,
    Effect,
    Trait,
    MapProperty,
    Troop,
    Learning,
  };

  struct Entry {
    SearchResult result;
    Kind kind;
    std::vector<std::string> cells;
  };

  void translate();
  void clearPointer();
  void placeControls();
  void focus(glacier::Widget* control);
  void updateTarget();
  [[nodiscard]] int currentMapId() const;
  void refreshNames();
  void updateCaption();
  void updateScope();
  void resetResults();
  bool run();
  bool finishSearch();
  [[nodiscard]] std::vector<std::string> describe(const SearchResult& result, Kind kind, bool verify) const;
  void filter();
  void step(int direction);
  void activate();

  glacier::JsonLayout* m_form{};
  glacier::ComboBox* m_type{};
  glacier::ComboBox* m_kind{};
  glacier::SpinBox* m_id{};
  glacier::LineEdit* m_query{};
  glacier::LineEdit* m_filter{};
  glacier::Label* m_searchLabel{};
  glacier::Label* m_resultsLabel{};
  glacier::Label* m_scope{};
  glacier::Label* m_status{};
  glacier::PushButton* m_object{};
  glacier::PushButton* m_search{};
  glacier::PushButton* m_clear{};
  glacier::PushButton* m_previous{};
  glacier::PushButton* m_next{};
  glacier::TableView* m_results{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::DialogButtonBox m_footer;
  std::optional<ReferenceSearchSource> m_source;
  std::shared_ptr<ReferenceSearchData> m_data;
  ObjectPicker m_picker;
  ObjectPicker::Objects m_names;
  std::vector<Entry> m_entries;
  std::vector<size_t> m_visible;
  SearchType m_target = SearchType::Switch;
  const Database* m_database{};
  ViewPointer m_pointer;
  glacier::ScopedConnection m_translation;
  bool m_rtl{};
  bool m_ready{};
  bool m_loading{};
  bool m_grouped{};
  bool m_searching{};
  bool m_searched{};
};
} // namespace editor

#endif
