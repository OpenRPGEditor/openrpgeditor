#pragma once
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/DocumentationController.hpp"
#include "Editor/Database/LocaleController.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <array>

namespace editor {
class ProjectArticle;

class ProjectTexts final : public glacier::Widget {
public:
  explicit ProjectTexts(DatabasePages& pages);
  void refresh();
  void filter(std::string_view text, bool byName);
  void setGeometry(const glacier::Rect& rect) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  using TopicAction = DocumentationController::Action;

  bool setupDocumentation();
  void showTopics();
  void showTopic();
  void changeTopic(TopicAction action);
  void editTopic(bool edit);
  void showHeadings();
  bool setupLocales();
  void readCatalog();
  void selectLanguages(int changed);
  void showStrings(bool requireKey = false);
  void selectString(int row);
  void navigate(int direction);
  bool activateLanguage(int side);
  void changeKey(bool add);
  void editString(int side, std::string_view value);
  void insertTag();
  bool matches(std::string_view value) const;

  DatabasePages& m_pages;
  glacier::JsonLayout* m_docs{};
  glacier::JsonLayout* m_locales{};
  glacier::JsonLayout* m_form{};
  glacier::ComboBox* m_popup{};
  bool m_pending{};
  glacier::Vec2 m_pointer{};
  bool m_ready{};
  bool m_updating{};
  std::string m_filter;
  bool m_byName{};

  DocumentationController m_documentation;
  glacier::ComboBox* m_topics{};
  glacier::ListWidget* m_headings{};
  glacier::LineEdit* m_name{};
  glacier::ScriptEditor* m_source{};
  ProjectArticle* m_preview{};
  std::vector<int> m_topicIds;
  std::vector<size_t> m_lines;
  int m_topic{};
  bool m_editing{};

  std::filesystem::path m_project;
  glacier::ComboBox* m_maps{};
  std::array<glacier::ComboBox*, 2> m_languages{};
  std::array<glacier::TextEdit*, 2> m_translations{};
  LocaleController m_controller;
  std::vector<int> m_mapIds;
  std::vector<std::string> m_codes;
  glacier::ComboBox* m_tags{};
  glacier::LineEdit* m_newKey{};
  glacier::LineEdit* m_search{};
  glacier::CheckBox* m_missing{};
  glacier::TableView* m_strings{};
  glacier::Label* m_keyLabel{};
  std::vector<std::string> m_keys;
  std::string m_key;
  int m_active{};
};
} // namespace editor
