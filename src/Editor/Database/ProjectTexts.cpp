#include "Editor/Database/ProjectTexts.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Database/ExtensionFiles.hpp"
#include "Editor/Database/ProjectDocumentation.ui.hpp"
#include "Editor/Database/ProjectLocales.ui.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <map>
#include <ranges>
#include <unordered_set>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = DatabasePages::Json;

std::string folded(std::string_view value) {
  std::string result(value);
  for (auto& c : result) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }

  return result;
}

std::string_view title(std::string_view line) {
  if (line.starts_with("~")) {
    line.remove_prefix(1);
  } else if (line.starts_with("#")) {
    while (line.starts_with("#")) {
      line.remove_prefix(1);
    }
  } else {
    return {};
  }

  while (line.starts_with(' ')) {
    line.remove_prefix(1);
  }

  return line;
}

template <typename F>
void eachLine(std::string_view text, F visit) {
  size_t index = 0;
  for (auto row : text | std::views::split('\n')) {
    std::string_view line(row);
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }

    visit(index++, line);
  }
}

void fit(glacier::Widget& parent) {
  for (const auto& child : parent.children()) {
    if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
      if (!dynamic_cast<glacier::Label*>(widget) && !dynamic_cast<glacier::CheckBox*>(widget)) {
        widget->setSizePolicy(glacier::SizePolicy::ignored());
      }

      if (widget->layout()) {
        fit(*widget);
      }
    }
  }
}
} // namespace

// The legacy ~ and ## markers are interpreted only for display. Editing
// always uses the exact project source, including comments and blank lines.
class ProjectArticle final : public glacier::Widget {
public:
  explicit ProjectArticle(glacier::Widget* parent = nullptr)
  : glacier::Widget(parent)
  , m_scroll(emplaceChild<glacier::ScrollBar>()) {}

  void setSource(std::string_view source) {
    if (source != m_text) {
      m_text = source;
      m_width = -1;
      m_scroll->setValue(0);
    }
  }

  void jump(size_t line) {
    m_jump = line;
  }

  void scroll(float delta) {
    m_scroll->setValue(m_scroll->value() - delta * 56);
  }

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    const auto bounds = geometry();
    const auto area = bounds.inset({8, 6, 22, 6});
    if (area.width <= 0 || area.height <= 0) {
      return;
    }

    const auto rev = glacier::FontManager::current().metricsRevision();
    if (m_width != area.width || m_revision != rev) {
      m_revision = rev;
      layoutText(renderer, area.width);
    }

    m_scroll->setGeometry({bounds.right() - 15, bounds.y, 15, bounds.height});
    m_scroll->setRange(0, glacier::util::max(0.f, m_height - area.height));
    m_scroll->setPageStep(area.height);
    if (m_jump) {
      if (*m_jump < m_offsets.size()) {
        m_scroll->setValue(m_offsets[*m_jump]);
      }

      m_jump.reset();
    }

    renderer.pushClipRect(area);
    for (const auto& row : m_rows) {
      const glacier::Vec2 pos{area.x + row.offset.x, area.y + row.offset.y - m_scroll->value()};
      if (pos.y > area.bottom()) {
        break;
      }

      if (pos.y + row.height < area.y) {
        continue;
      }

      if (!row.image.isNull()) {
        renderer.drawImage({pos.x, pos.y, row.width, row.height}, row.image);
      } else if (row.text.empty()) {
        renderer.drawRectFilled({pos.x, pos.y, area.width, 1}, theme.palette.border);
      } else {
        renderer.drawText(pos, row.text, theme.palette.textPrimary, row.font);
      }
    }

    renderer.popClipRect();
  }

private:
  struct Row {
    glacier::Vec2 offset;
    float height;
    std::string text;
    glacier::FontDescriptor font;
    glacier::Image image;
    float width{};
  };

  void layoutText(glacier::render::Renderer& renderer, float width) {
    m_width = width;
    m_height = 0;
    m_rows.clear();
    m_offsets.clear();
    eachLine(m_text, [&](size_t, std::string_view line) {
      m_offsets.push_back(m_height);
      if (line == "/##") {
        return;
      }

      if (line.empty()) {
        m_height += 10;
        return;
      }

      if (line.starts_with('~') || line == "---") {
        m_rows.push_back({{0, m_height + 4}, 1});
        m_height += 12;
        if (line == "~" || line == "---") {
          return;
        }
      }

      if (line.starts_with("\\p")) {
        const auto path = line.substr(2);
        if (!path.contains("..") && !path.contains('/') && !path.contains('\\')) {
          auto image = ResourceManager::instance()->loadEditorTexture(path);
          if (!image.isNull() && image.width() > 0) {
            const float w = glacier::util::min(width, float(image.width()));
            const float h = w * image.height() / image.width();
            m_rows.push_back({{0, m_height}, h, {}, {}, std::move(image), w});
            m_height += h + 4;
            return;
          }
        }
      }

      auto font = glacier::FontManager::current().defaultFont();
      std::string prefix;
      float x = 0;
      if (auto heading = title(line); !heading.empty()) {
        font.weight = glacier::FontWeight::Bold;
        font.pointSize *= 1.15f;
        line = heading;
      } else {
        if (line.starts_with("\\t")) {
          x += 22;
          line.remove_prefix(2);
        }

        if (line.starts_with("\\f")) {
          float scale{};
          auto [end, err] = std::from_chars(line.data() + 2, line.data() + line.size(), scale);
          if (err == std::errc{} && scale >= .5f && scale <= 3.f) {
            font.pointSize *= scale;
            line.remove_prefix(end - line.data());
          }
        }

        if (line.starts_with('-') || line.starts_with('>')) {
          prefix = line.front() == '-' ? "• " : "→ ";
          line.remove_prefix(1);
        }
      }

      const float height = renderer.measureText("Ag", font).height + 4;
      std::string current = prefix;
      auto flush = [&] {
        if (!current.empty()) {
          m_rows.push_back({{x, m_height}, height, std::move(current), font});
        }

        current.clear();
        m_height += height;
      };

      for (auto word : line | std::views::split(' ')) {
        std::string_view value(word);
        if (!current.empty() && renderer.measureText(current, font).width + renderer.measureText(value, font).width > width - x) {
          flush();
        }

        if (renderer.measureText(value, font).width > width - x) {
          while (!value.empty()) {
            size_t length = 1;
            while (length < value.size() && (static_cast<unsigned char>(value[length]) & 192) == 128) {
              ++length;
            }

            const auto glyph = value.substr(0, length);
            if (!current.empty() && renderer.measureText(current, font).width + renderer.measureText(glyph, font).width > width - x) {
              flush();
            }

            current += glyph;
            value.remove_prefix(length);
          }
        } else {
          current += value;
        }

        current += ' ';
      }

      flush();
    });
  }

  glacier::ScrollBar* m_scroll;
  std::string m_text;
  std::vector<Row> m_rows;
  std::vector<float> m_offsets;
  std::optional<size_t> m_jump;
  float m_width = -1;
  float m_height{};
  uint64_t m_revision{};
};

ProjectTexts::ProjectTexts(DatabasePages& pages)
: m_pages(pages) {
  m_docs = emplaceChild<glacier::JsonLayout>();
  m_locales = emplaceChild<glacier::JsonLayout>();
  m_docs->factory().registerType<ProjectArticle>("ProjectArticle", "Display", "Widget");
  m_ready = setupDocumentation() && setupLocales();
  for (auto* form : {m_docs, m_locales}) {
    fit(*form);
    form->setVisible(false);
  }
}

bool ProjectTexts::setupDocumentation() {
  FormBindings form(*m_docs, "ProjectDocumentation");
  if (!form.load<glacier::generated::PROJECT_DOCUMENTATION>()) {
    return false;
  }

  form.bind(m_topics, "topics");
  form.bind(m_headings, "headings");
  form.bind(m_name, "topicName");
  form.bind(m_source, "source");
  form.bind(m_preview, "preview");
  glacier::PushButton *edit{}, *apply{};
  form.bind(edit, "editTopic");
  form.bind(apply, "applyTopic");
  if (!form.valid() || !m_docs->widget("syntax")) {
    return false;
  }

  m_source->setLanguage({.name = "Markdown", .markdown = true});

  struct Action {
    const char* id;
    TopicAction action;
    std::string tip;
  };

  for (const Action& action : {Action{"addTopic", TopicAction::Add, glacier::tr("Add topic")}, Action{"removeTopic", TopicAction::Remove, glacier::tr("Remove topic")},
                               Action{"topicUp", TopicAction::Up, glacier::tr("Move topic up")}, Action{"topicDown", TopicAction::Down, glacier::tr("Move topic down")}}) {
    glacier::PushButton* button{};
    form.bind(button, action.id);
    if (!button) {
      return false;
    }

    button->setToolTip(action.tip);
    button->clicked.connect([this, kind = action.action] {
      changeTopic(kind);
    });
  }

  edit->clicked.connect([this] {
    editTopic(true);
  });

  apply->clicked.connect([this] {
    editTopic(false);
    showTopics();
  });

  m_topics->currentIndexChanged.connect([this](int index) {
    if (!m_updating && index >= 0 && index < int(m_topicIds.size())) {
      m_topic = m_topicIds[index];
      m_editing = false;
      showTopic();
    }
  });

  m_headings->rowSelected.connect([this](int index) {
    if (index < 0 || index >= int(m_lines.size())) {
      return;
    }

    if (m_editing) {
      m_source->goToLine(m_lines[index]);
    } else {
      m_preview->jump(m_lines[index]);
    }
  });

  m_name->textChanged.connect([this](std::string_view name) {
    if (!m_updating && m_editing && m_topic >= 0) {
      m_pages.set(std::format("/docs/0/names/{}", m_topic), name);
    }
  });

  m_source->textChanged.connect([this](std::string_view text) {
    if (!m_updating && m_editing && m_topic >= 0 && m_pages.set(std::format("/docs/0/texts/{}", m_topic), text)) {
      showHeadings();
    }
  });

  return true;
}

void ProjectTexts::editTopic(bool edit) {
  m_editing = edit && m_topic >= 0;
  m_docs->widget("editTopic")->setEnabled(!m_editing && m_topic >= 0);
  m_docs->widget("applyTopic")->setEnabled(m_editing);
  m_docs->widget("syntax")->setVisible(m_editing);
  m_name->setReadOnly(!m_editing);
  m_source->setVisible(m_editing);
  m_preview->setVisible(!m_editing);
  if (!m_editing) {
    m_preview->setSource(m_topic < 0 ? glacier::tr("No documentation available.") : std::string(m_source->text()));
  }

  m_docs->setGeometry(geometry());
}

void ProjectTexts::showHeadings() {
  m_lines.clear();
  m_headings->clear();
  eachLine(m_source->text(), [this](size_t index, std::string_view line) {
    if (auto heading = title(line); !heading.empty()) {
      m_headings->addItem(std::string(heading));
      m_lines.push_back(index);
    }
  });
}

void ProjectTexts::showTopic() {
  m_updating = true;
  const auto& docs = m_pages.document()["docs"];
  const auto count = docs.empty() ? 0 : int(docs[0]["names"].size());
  m_docs->widget("addTopic")->setEnabled(m_filter.empty());
  m_docs->widget("removeTopic")->setEnabled(m_topic >= 0);
  m_docs->widget("topicUp")->setEnabled(m_topic > 0);
  m_docs->widget("topicDown")->setEnabled(m_topic >= 0 && m_topic + 1 < count);
  m_name->setText(m_topic < 0 ? "" : docs[0]["names"][m_topic].get<std::string>());
  auto text = m_topic < 0 ? "" : docs[0]["texts"][m_topic].get<std::string>();
  if (text != m_source->text()) {
    m_source->setText(std::move(text));
  }

  showHeadings();
  editTopic(m_editing);
  m_updating = false;
}

void ProjectTexts::showTopics() {
  m_updating = true;
  const auto& docs = m_pages.document()["docs"];
  m_topicIds.clear();
  std::vector<std::string> names;
  int selected = 0;
  if (!docs.empty()) {
    const auto& data = docs[0];
    for (int i = 0; i < int(data["names"].size()); ++i) {
      const auto& name = data["names"][i].get_ref<const std::string&>();
      if (!matches(name) && (m_byName || !matches(data["texts"][i].get_ref<const std::string&>()))) {
        continue;
      }

      if (i <= m_topic) {
        selected = int(names.size());
      }

      names.push_back(name.empty() ? glacier::tr("Untitled") : name);
      m_topicIds.push_back(i);
    }
  }

  m_topic = names.empty() ? -1 : m_topicIds[selected];
  m_topics->setItems(std::move(names));
  m_topics->setCurrentIndex(selected);
  showTopic();
}

void ProjectTexts::changeTopic(TopicAction action) {
  auto docs = m_pages.document()["docs"];
  if (docs.empty()) {
    docs.push_back({{"names", Json::array()}, {"texts", Json::array()}});
  }

  auto& names = docs[0]["names"];
  auto& texts = docs[0]["texts"];
  const int count = int(names.size());
  int next = m_topic;
  if (action == TopicAction::Add) {
    names.push_back(glacier::tr("New topic"));
    texts.push_back("");
    next = count;
  } else if (m_topic < 0 || m_topic >= count) {
    return;
  } else if (action == TopicAction::Remove) {
    names.erase(m_topic);
    texts.erase(m_topic);
    next = glacier::util::min(m_topic, count - 2);
  } else {
    next += action == TopicAction::Up ? -1 : 1;
    if (next < 0 || next >= count) {
      return;
    }

    names[next].swap(names[m_topic]);
    texts[next].swap(texts[m_topic]);
  }

  if (m_pages.set("/docs", std::move(docs))) {
    m_topic = next;
    m_editing = action == TopicAction::Add;
    showTopics();
  }
}

namespace {
constexpr std::array TAGS{"\\S[1]", "\\V[1]", "\\N[1]", "\\P[1]", "\\C[1]", "\\G", "\\I[1]", "\\{", "\\}", "\\$", "\\.", "\\|", "\\!", "\\>", "\\<", "\\^"};

std::string label(const Json& object, std::string_view key) {
  auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

std::string_view translation(const Json* doc, std::string_view key) {
  if (!doc) {
    return {};
  }

  const auto it = doc->find(key);
  return it == doc->end() ? std::string_view{} : it->get_ref<const std::string&>();
}

std::string oneLine(std::string_view text) {
  std::string result(text);
  std::ranges::replace(result, '\n', ' ');
  return result;
}
} // namespace

bool ProjectTexts::setupLocales() {
  FormBindings form(*m_locales, "ProjectLocales");
  if (!form.load<glacier::generated::PROJECT_LOCALES>()) {
    return false;
  }

  form.bind(m_maps, "maps");
  form.bind(m_languages[0], "primary");
  form.bind(m_languages[1], "secondary");
  form.bind(m_translations[0], "left");
  form.bind(m_translations[1], "right");
  form.bind(m_tags, "tags");
  form.bind(m_newKey, "newKey");
  form.bind(m_search, "search");
  form.bind(m_missing, "missing");
  form.bind(m_strings, "strings");
  form.bind(m_keyLabel, "key");
  glacier::PushButton *add{}, *remove{}, *previous{}, *next{}, *insert{};
  form.bind(add, "addKey");
  form.bind(remove, "removeKey");
  form.bind(previous, "previous");
  form.bind(next, "next");
  form.bind(insert, "insert");
  if (!form.valid()) {
    return false;
  }

  m_maps->currentIndexChanged.connect([this](int) {
    if (!m_updating) {
      selectLanguages(-1);
    }
  });

  for (int i = 0; i < 2; ++i) {
    m_languages[i]->currentIndexChanged.connect([this, i](int) {
      if (!m_updating) {
        selectLanguages(i);
      }
    });

    m_translations[i]->setLanguage({.name = "Text", .quotes = ""});
    m_translations[i]->textChanged.connect([this, i](std::string_view text) {
      if (!m_updating) {
        editString(i, text);
      }
    });
  }

  m_missing->toggled.connect([this](bool) {
    showStrings();
  });

  m_search->textChanged.connect([this](std::string_view) {
    showStrings();
  });

  m_strings->rowSelected.connect([this](int row) {
    if (!m_updating) {
      selectString(row);
    }
  });

  m_strings->setColumnsResizable(true);
  const std::array names{glacier::tr("Speed"),      glacier::tr("Variable"),  glacier::tr("Actor"),          glacier::tr("Party member"), glacier::tr("Color"),
                         glacier::tr("Currency"),   glacier::tr("Icon"),      glacier::tr("Larger text"),    glacier::tr("Smaller text"), glacier::tr("Gold window"),
                         glacier::tr("Short wait"), glacier::tr("Long wait"), glacier::tr("Wait for input"), glacier::tr("Instant text"), glacier::tr("End instant text"),
                         glacier::tr("Skip pause")};
  for (size_t i = 0; i < TAGS.size(); ++i) {
    m_tags->addItem(std::format("{}  {}", TAGS[i], names[i]));
  }

  add->setToolTip(glacier::tr("Add a translation key to the active language"));
  remove->setToolTip(glacier::tr("Delete the selected key from the active language"));
  previous->setToolTip(glacier::tr("Previous untranslated pair"));
  next->setToolTip(glacier::tr("Next untranslated pair"));
  add->clicked.connect([this] {
    changeKey(true);
  });

  remove->clicked.connect([this] {
    changeKey(false);
  });

  previous->clicked.connect([this] {
    navigate(-1);
  });

  next->clicked.connect([this] {
    navigate(1);
  });

  insert->clicked.connect([this] {
    insertTag();
  });

  return true;
}

void ProjectTexts::readCatalog() {
  m_updating = true;
  m_active = 0;
  m_mapIds.clear();
  m_codes.clear();
  m_key.clear();
  const auto input = rpgm::DatabaseDocuments::read(m_project / "locales" / extensionFiles::LOCALES);
  static const Json noCatalog;
  const auto& catalog = input ? input->value() : noCatalog;
  const auto languages = catalog.find("locales");
  std::map<std::string, std::string> labels;
  const auto valid = [](std::string_view code) {
    return !code.empty() && code.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == code.npos;
  };

  if (languages != catalog.end() && languages->is_object()) {
    for (const auto& [code, data] : languages->items()) {
      if (valid(code)) {
        labels[code] = label(data, "description");
      }
    }
  }

  std::error_code ec;
  for (fs::directory_iterator it(m_project / "locales", ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    const auto code = it->path().filename().string();
    if (valid(code) && fs::is_directory(it->symlink_status(ec))) {
      labels.try_emplace(code);
    }
  }

  if (labels.empty()) {
    labels.emplace("en", glacier::tr("English"));
  }

  auto preferred = label(catalog, "defaultLocale");
  if (!labels.contains(preferred)) {
    preferred = labels.contains("en") ? "en" : labels.begin()->first;
  }

  m_codes.push_back(preferred);
  for (const auto& [code, name] : labels) {
    if (code != preferred) {
      m_codes.push_back(code);
    }
  }

  std::vector<std::string> names;
  for (const auto& code : m_codes) {
    names.push_back(labels[code].empty() ? code : std::format("{} ({})", labels[code], code));
  }

  for (auto* combo : m_languages) {
    combo->setItems(names);
  }

  m_languages[1]->setCurrentIndex(1);
  m_languages[1]->setEnabled(m_codes.size() > 1);
  std::map<int, std::string> maps;
  const auto mapNames = rpgm::databaseInput(m_project / rpgm::files::projectRelative(rpgm::files::MAP_INFOS));
  static const Json empty;
  const auto& info = mapNames ? mapNames->value() : empty;
  if (info.is_array()) {
    for (size_t i = 1; i < info.size() && i <= 9999; ++i) {
      if (info[i].is_object()) {
        maps[int(i)] = label(info[i], "name");
      }
    }
  }

  for (const auto& code : m_codes) {
    ec.clear();
    if (!fs::is_directory(fs::symlink_status(m_project / "locales" / code, ec))) {
      continue;
    }

    for (fs::directory_iterator it(m_project / "locales" / code, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
      const auto file = it->path().filename().string();
      if (file.size() != 12 || !file.starts_with("Map") || !file.ends_with(".json")) {
        continue;
      }

      int id{};
      const auto [end, error] = std::from_chars(file.data() + 3, file.data() + 7, id);
      if (error == std::errc{} && end == file.data() + 7 && id > 0) {
        maps.try_emplace(id);
      }
    }
  }

  if (maps.empty()) {
    maps.emplace(1, "");
  }

  names.clear();
  for (const auto& [id, name] : maps) {
    const auto number = std::format("{:04}", id);
    names.push_back(name.starts_with(number + " ") ? name : number + "  " + name);
    m_mapIds.push_back(id);
  }

  m_maps->setItems(std::move(names));
  m_updating = false;
}

bool ProjectTexts::activateLanguage(int side) {
  if (!m_documents[side]) {
    return false;
  }

  const auto& code = m_codes[m_languages[side]->currentIndex()];
  if (!m_pages.selectLocale(code, m_mapIds[m_maps->currentIndex()])) {
    return false;
  }

  m_active = side;
  m_locales->widget("removeKey")->setEnabled(m_documents[side]->contains(m_key));
  return true;
}

void ProjectTexts::selectLanguages(int changed) {
  m_updating = true;
  if (changed >= 0 && m_codes.size() > 1 && m_languages[0]->currentIndex() == m_languages[1]->currentIndex()) {
    m_languages[1 - changed]->setCurrentIndex((m_languages[changed]->currentIndex() + 1) % m_codes.size());
  }

  std::vector<std::string> headers;
  for (int side = 0; side < 2; ++side) {
    auto* combo = m_languages[side];
    const bool available = side == 0 || m_codes.size() > 1;
    m_documents[side] = available ? m_pages.localeDocument(m_codes[combo->currentIndex()], m_mapIds[m_maps->currentIndex()]) : nullptr;
    if (!available) {
      headers.push_back(glacier::tr("No comparison language"));
    } else if (!m_documents[side]) {
      headers.push_back(m_pages.error());
    } else {
      headers.emplace_back(combo->currentText());
    }

    m_translations[side]->setVisible(available);
  }

  m_strings->setHeaders(std::move(headers));
  m_updating = false;
  if (changed >= 0) {
    m_active = changed;
  }

  const bool valid = activateLanguage(m_active) || activateLanguage(1 - m_active);
  m_locales->widget("addKey")->setEnabled(valid);
  showStrings();
}

void ProjectTexts::showStrings() {
  if (m_updating) {
    return;
  }

  m_updating = true;
  m_strings->clearRows();
  m_keys.clear();
  const auto query = folded(m_search->text());
  std::unordered_set<std::string_view> seen;
  int selected = 0;
  for (const auto* doc : m_documents) {
    if (!doc) {
      continue;
    }

    for (const auto& [key, value] : doc->items()) {
      if (!seen.insert(key).second) {
        continue;
      }

      const auto left = translation(m_documents[0], key);
      const auto right = translation(m_documents[1], key);
      if (m_missing->isChecked() && !left.empty() && !right.empty()) {
        continue;
      }

      if (!matches(key) && (m_byName || (!matches(left) && !matches(right)))) {
        continue;
      }

      if (!query.empty() && !folded(key).contains(query) && !folded(left).contains(query) && !folded(right).contains(query)) {
        continue;
      }

      if (key == m_key) {
        selected = int(m_keys.size());
      }

      m_keys.push_back(key);
      m_strings->addRow({oneLine(left), oneLine(right)});
    }
  }

  m_updating = false;
  selectString(m_keys.empty() ? -1 : selected);
}

void ProjectTexts::selectString(int row) {
  m_updating = true;
  const bool valid = row >= 0 && row < int(m_keys.size());
  m_key = valid ? m_keys[row] : "";
  m_keyLabel->setText(valid ? m_key : glacier::tr("No matching translations"));
  m_strings->setSelectedRow(row);
  if (valid) {
    m_strings->scrollToRow(row);
  }

  for (int side = 0; side < 2; ++side) {
    auto* text = m_translations[side];
    text->setEnabled(valid && m_documents[side]);
    const auto value = valid ? translation(m_documents[side], m_key) : std::string_view{};
    if (text->text() != value) {
      text->setText(std::string(value));
    }
  }

  m_locales->widget("removeKey")->setEnabled(valid && m_documents[m_active] && m_documents[m_active]->contains(m_key));
  m_locales->widget("insert")->setEnabled(valid && m_documents[m_active]);
  m_updating = false;
}

void ProjectTexts::navigate(int direction) {
  const int size = int(m_keys.size());
  for (int offset = 1; offset <= size; ++offset) {
    const auto row = (m_strings->selectedRow() + direction * offset + size) % size;
    if (translation(m_documents[0], m_keys[row]).empty() || translation(m_documents[1], m_keys[row]).empty()) {
      selectString(row);
      break;
    }
  }
}

void ProjectTexts::changeKey(bool add) {
  if (!activateLanguage(m_active)) {
    return;
  }

  auto next = m_pages.document();
  if (add) {
    std::string key(m_newKey->text());
    if (key.empty()) {
      for (size_t i = 1;; ++i) {
        key = std::to_string(i);
        if (!next.contains(key) && (!m_documents[1 - m_active] || !m_documents[1 - m_active]->contains(key))) {
          break;
        }
      }
    }

    if (!next.contains(key)) {
      next[key] = "";
    }

    m_key = key;
    m_newKey->setText({});
  } else {
    next.erase(m_key);
  }

  if (m_pages.set("", std::move(next))) {
    showStrings();
  }
}

void ProjectTexts::editString(int side, std::string_view value) {
  const int row = m_strings->selectedRow();
  if (row < 0 || !activateLanguage(side)) {
    return;
  }

  Json::json_pointer path;
  path /= m_key;
  if (m_pages.set(path.to_string(), value)) {
    m_strings->setCellText(row, side, oneLine(value));
    m_locales->widget("removeKey")->setEnabled(true);
  }
}

void ProjectTexts::insertTag() {
  auto* field = m_translations[m_active];
  if (!field->isEnabled() || m_tags->currentIndex() < 0) {
    return;
  }

  for (auto* item : glacier::FocusChain(*m_locales).tabStops()) {
    item->setFocused(item == field);
  }

  field->handleEvent({.type = glacier::render::InputEventType::TextInput, .text = TAGS[m_tags->currentIndex()]});
}

bool ProjectTexts::matches(std::string_view value) const {
  return m_filter.empty() || folded(value).contains(m_filter);
}

void ProjectTexts::filter(std::string_view text, bool byName) {
  m_filter = folded(text);
  m_byName = byName;
  if (isVisible() && m_form && m_pages.category() == (m_form == m_docs ? 18 : 19)) {
    if (m_form == m_docs) {
      showTopics();
    } else {
      showStrings();
    }
  }
}

void ProjectTexts::refresh() {
  if (!m_ready) {
    return;
  }

  if (m_popup) {
    m_popup->hidePopup();
  }

  m_popup = nullptr;
  m_pending = false;
  const int type = m_pages.category();
  m_docs->setVisible(type == 18);
  m_locales->setVisible(type == 19);
  m_form = type == 18 ? m_docs : type == 19 ? m_locales : nullptr;
  if (!m_form) {
    return;
  }

  if (type == 18) {
    showTopics();
  } else {
    const auto project = m_pages.file().parent_path().parent_path().parent_path();
    if (m_project != project || m_codes.empty()) {
      m_project = project;
      readCatalog();
    }

    selectLanguages(-1);
  }

  m_form->setGeometry(geometry());
}

void ProjectTexts::setGeometry(const glacier::Rect& rect) {
  glacier::Widget::setGeometry(rect);
  if (m_form) {
    m_form->setGeometry(rect);
  }
}

bool ProjectTexts::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || !m_form) {
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m_pointer = {event.x, event.y};
  }

  if (m_popup && m_popup->isPopupVisible() && m_popup->handlePopupEvent(event)) {
    return true;
  }

  if (event.type == MouseDown && (!geometry().contains(m_pointer) || !viewport.contains(m_pointer))) {
    for (auto* item : glacier::FocusChain(*m_form).tabStops()) {
      item->setFocused(false);
    }

    return false;
  }

  const bool docs = m_form == m_docs;
  glacier::TableView* table = docs ? m_headings : m_strings;
  if (table->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseMove) {
    table->handleMouseMove(m_pointer);
  }

  if (event.type == MouseWheel) {
    if (!viewport.contains(m_pointer) || !geometry().contains(m_pointer)) {
      return false;
    }

    if (table->handleWheel(event.y, m_pointer)) {
      return true;
    }

    if (docs && !m_editing && m_preview->geometry().contains(m_pointer)) {
      m_preview->scroll(event.y);
      return true;
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    glacier::FocusChain(*m_form).handleEvent(event);
    if (table->handleClick(m_pointer, event.clicks)) {
      return true;
    }

    if (auto* combo = dynamic_cast<glacier::ComboBox*>(m_form->widgetAt(m_pointer)); combo && combo->isEnabled()) {
      m_popup = combo;
      m_pending = true;
      return true;
    }

    if (!docs) {
      for (int side = 0; side < 2; ++side) {
        if (m_translations[side]->isFocused()) {
          activateLanguage(side);
        }
      }
    }
  }

  if (auto* current = glacier::FocusChain(*m_form).current()) {
    if (auto* input = dynamic_cast<glacier::ScriptEditor*>(current); input && input->handleEvent(event)) {
      return true;
    }

    if (auto* combo = dynamic_cast<glacier::ComboBox*>(current); combo && (event.type == KeyEnter || event.type == KeySpace)) {
      m_popup = combo;
      m_pending = true;
      return true;
    }

    if (current == m_newKey && event.type == KeyEnter) {
      changeKey(true);
      return true;
    }
  }

  return m_form->handleEvent(event);
}

void ProjectTexts::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isVisible() || !m_form) {
    return;
  }

  if (m_popup) {
    if (m_pending) {
      m_popup->showPopup(renderer);
      m_pending = false;
    }

    m_popup->pollPopupEvents();
  }

  glacier::Widget::render(renderer, theme);
  if (m_popup) {
    m_popup->renderPopup(renderer, theme);
  }
}
} // namespace editor
