#include "Editor/Scripting/ScriptTypes.hpp"

#include <algorithm>
#include <cctype>
#include <utility>
#include <vector>

namespace ore::script {
namespace {
using Language = ScriptTypes::Language;
using Members = ScriptTypes::Members;
using Completion = glacier::ScriptCompletion;
constexpr auto none = std::string_view::npos;

bool initial(unsigned char ch) {
  return ch == '_' || ch == '$' || ch >= 128 || std::isalpha(ch);
}

bool identifier(unsigned char ch) {
  return initial(ch) || std::isdigit(ch);
}

bool member(std::string_view token) {
  return token == "." || token == "?." || token == "::";
}

std::string qualify(std::string_view owner, std::string_view name) {
  return owner.empty() ? std::string(name) : std::string(owner) + "::" + std::string(name);
}

std::string element(std::string_view type) {
  if (type.starts_with("array<") && type.ends_with('>')) {
    return std::string(type.substr(6, type.size() - 7));
  }

  return {};
}

struct Token {
  std::string_view word;
  size_t offset{};
  size_t match{none};
};

class Tokens {
public:
  explicit Tokens(std::string_view source, size_t position = none)
  : cursor(position)
  , begin(position)
  , end(position) {
    std::vector<size_t> stack;
    for (size_t pos = 0; pos < source.size();) {
      const auto start = pos;
      const auto ch = static_cast<unsigned char>(source[pos++]);
      if (std::isspace(ch)) {
        continue;
      }

      const auto tail = source.substr(start);
      if (tail.starts_with("//") || tail.starts_with("/*")) {
        const bool line = tail.starts_with("//");
        const auto close = line ? source.find('\n', pos + 1) : source.find("*/", pos + 1);
        pos = close == none ? source.size() : close + (line ? 0 : 2);
        if (start < cursor && (cursor < pos || ((line || close == none) && cursor == pos))) {
          ignored = true;
          return;
        }

        continue;
      }

      if (ch == '"' || ch == '\'' || ch == '`') {
        bool closed{};
        while (pos < source.size()) {
          const auto letter = source[pos++];
          if (letter == '\\' && pos < source.size()) {
            ++pos;
          } else if (static_cast<unsigned char>(letter) == ch) {
            closed = true;
            break;
          }
        }

        if (start < cursor && (cursor < pos || (!closed && cursor == pos))) {
          ignored = true;
          return;
        }
      } else if (identifier(ch)) {
        while (pos < source.size() && identifier(source[pos])) {
          ++pos;
        }

        if (initial(ch) && start <= cursor && pos >= cursor) {
          begin = start;
          end = pos;
        }
      } else if (tail.starts_with("::") || tail.starts_with("?.")) {
        ++pos;
      }

      if (pos <= begin) {
        prefix = words.size() + 1;
      }

      words.push_back({source.substr(start, pos - start), start});
      if (ch == '(' || ch == '[' || ch == '{') {
        stack.push_back(words.size() - 1);
      } else if (!stack.empty() && (ch == ')' || ch == ']' || ch == '}')) {
        const auto open = stack.back();
        const auto left = words[open].word;
        if ((left == "(" && ch == ')') || (left == "[" && ch == ']') || (left == "{" && ch == '}')) {
          words[open].match = words.size() - 1;
          words.back().match = open;
          stack.pop_back();
        }
      }
    }
  }

  std::string_view operator[](size_t index) const {
    return index < words.size() ? words[index].word : std::string_view{};
  }

  size_t match(size_t index) const {
    return index < words.size() ? words[index].match : none;
  }

  bool name(size_t index) const {
    return !(*this)[index].empty() && initial((*this)[index].front());
  }

  size_t cursor;
  size_t begin;
  size_t end;
  size_t prefix{};
  bool ignored{};
  std::vector<Token> words;
};

bool modifier(std::string_view word) {
  return word == "const" || word == "private" || word == "protected" || word == "public" || word == "shared" || word == "abstract" || word == "final" || word == "external";
}

// Read a declaration without requiring a complete function body.
std::string declaredType(const Tokens& tokens, size_t& index) {
  while (modifier(tokens[index])) {
    ++index;
  }

  if (!tokens.name(index) || tokens[index] == "return" || tokens[index] == "new" || tokens[index] == "class" || tokens[index] == "namespace" || tokens[index] == "interface" ||
      tokens[index] == "enum") {
    return {};
  }

  std::string type(tokens[index++]);
  while (tokens[index] == "::" && tokens.name(index + 1)) {
    type = qualify(type, tokens[index + 1]);
    index += 2;
  }

  if (tokens[index] == "<") {
    int depth = 0;
    const auto start = index;
    do {
      const auto word = tokens[index++];
      if (word.empty() || index - start > 64 || word == ";" || word == "{") {
        return {};
      }

      if (word == "<") {
        ++depth;
      } else if (word == ">") {
        --depth;
      }

      if (word != "@" && word != "const") {
        type += word;
      }
    } while (depth > 0);
  }

  while (tokens[index] == "[" && tokens[index + 1] == "]") {
    type = "array<" + type + ">";
    index += 2;
  }

  if (tokens[index] == "@") {
    ++index;
    if (tokens[index] == "+") {
      ++index;
    }
  }

  if (tokens[index] == "&") {
    ++index;
    if (tokens[index] == "in" || tokens[index] == "out" || tokens[index] == "inout") {
      ++index;
    }
  }

  return type;
}

struct Scope {
  std::string owner;
  Members locals;
};

std::string_view scopeToken(const Tokens& tokens, size_t index) {
  while (index > 0 && modifier(tokens[index - 1])) {
    --index;
  }

  return index ? tokens[index - 1] : std::string_view{};
}

bool startsDeclaration(const Tokens& tokens, size_t index) {
  const auto prior = scopeToken(tokens, index);
  return prior.empty() || prior == "{" || prior == "}" || prior == ";" || prior == "(";
}

std::string parentName(const Tokens& tokens, size_t begin) {
  if ((tokens[begin + 2] == ":" || tokens[begin + 2] == "extends") && tokens.name(begin + 3)) {
    return std::string(tokens[begin + 3]);
  }

  return {};
}

// Link the declarations in the current buffer, including functions and types
// declared below the cursor. Function bodies are deliberately skipped here.
void declarations(const Tokens& tokens, ScriptTypes& table) {
  std::vector<std::string> owners{""};
  for (size_t index = 0; index < tokens.words.size(); ++index) {
    const auto word = tokens[index];
    if (word == "}") {
      if (owners.size() > 1) {
        owners.pop_back();
      }

      continue;
    }

    if (word == "{") {
      if (tokens.match(index) == none) {
        break;
      }

      index = tokens.match(index);
      continue;
    }

    if ((word == "class" || word == "interface" || word == "namespace" || word == "enum") && tokens.name(index + 1)) {
      const auto name = tokens[index + 1];
      const auto type = qualify(owners.back(), name);
      table.add(owners.back(), std::string(name), type, std::string(word) + " " + type);
      table.inherit(type, parentName(tokens, index));
      auto open = index + 2;
      while (!tokens[open].empty() && tokens[open] != "{" && tokens[open] != ";") {
        ++open;
      }

      if (tokens[open] == "{") {
        owners.push_back(type);
        index = open;
        if (word == "enum") {
          for (auto item = open + 1; item < tokens.words.size() && tokens[item] != "}"; ++item) {
            if (tokens.name(item) && (item == open + 1 || tokens[item - 1] == ",")) {
              table.add(type, std::string(tokens[item]), type);
            }
          }
        }
      }

      continue;
    }

    if (!tokens.name(index) || !startsDeclaration(tokens, index)) {
      continue;
    }

    auto name = index;
    auto type = declaredType(tokens, name);
    if (type.empty() || type == "auto" || type == "var" || type == "let" || type == "function" || !tokens.name(name)) {
      continue;
    }

    const auto after = tokens[name + 1];
    if (after == "(" || after == ";" || after == "=" || after == "{") {
      auto label = std::string(tokens[name]);
      auto declaration = type + " " + label;
      if (after == "(") {
        declaration += "()";
      }

      table.add(owners.back(), std::move(label), std::move(type), std::move(declaration));
      index = name;
      if (after == "(" && tokens.match(name + 1) != none) {
        index = tokens.match(name + 1);
      }
    }
  }
}

class Query {
public:
  Query(std::string_view source, const Tokens& tokens, const ScriptTypes& api, Language language)
  : m_source(source)
  , m_tokens(tokens)
  , m_api(api)
  , m_language(language) {
    if (m_language == Language::AngelScript) {
      declarations(tokens, m_draft);
    }

    scopes();
  }

  glacier::ScriptResolution result() const {
    glacier::ScriptResolution result;
    result.begin = m_tokens.begin;
    result.end = m_tokens.end;
    const auto pos = m_tokens.prefix;
    const auto last = pos ? m_tokens[pos - 1] : std::string_view{};
    const auto typed = m_source.substr(result.begin, result.end - result.begin);
    const auto prefix = typed.substr(0, m_tokens.cursor - result.begin);
    result.member = member(last);
    Members matches;
    const auto collect = [&](const Members& entries) {
      for (auto it = entries.lower_bound(prefix); it != entries.end() && it->first.starts_with(prefix); ++it) {
        matches.try_emplace(it->first, it->second);
      }
    };

    if (result.member) {
      const auto type = expression(pos - 1);
      if (type.empty()) {
        return result;
      }

      result.type = type;
      visit(type, collect);
    } else if (typed.empty() && (last == ")" || last == "]")) {
      result.type = expression(pos);
      return result;
    } else {
      for (auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it) {
        collect(it->locals);
        if (!it->owner.empty()) {
          visit(it->owner, collect);
        }
      }

      collect(m_draft.members({}));
      collect(m_api.members({}));
    }

    for (auto& [name, item] : matches) {
      if (name == typed) {
        result.type = item.type;
      }

      result.suggestions.push_back(std::move(item));
    }

    return result;
  }

private:
  void visit(std::string_view type, const auto& collect) const {
    // A half-written class can inherit from itself. Never follow a cycle.
    for (int depth = 0; !type.empty() && depth < 32; ++depth) {
      if (type.starts_with("array<")) {
        type = "array";
      }

      collect(m_draft.members(type));
      collect(m_api.members(type));
      const auto base = m_draft.base(type);
      type = base.empty() ? m_api.base(type) : base;
    }
  }

  std::string lookup(std::string_view owner, std::string_view name) const {
    std::string found;
    const auto collect = [&](const Members& entries) {
      if (const auto item = entries.find(name); item != entries.end() && found.empty()) {
        found = item->second.type;
      }
    };

    if (owner.empty()) {
      for (auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it) {
        collect(it->locals);
        if (!it->owner.empty()) {
          visit(it->owner, collect);
        }
      }

      collect(m_draft.members({}));
      collect(m_api.members({}));
    } else {
      visit(owner, collect);
    }

    return found;
  }

  std::string expression(size_t end, int depth = 0) const {
    if (!end || depth > 64) {
      return {};
    }

    const auto index = end - 1;
    const auto word = m_tokens[index];
    if (word == ")" || word == "]") {
      const auto open = m_tokens.match(index);
      if (open == none) {
        return {};
      }

      if (word == "]") {
        if (open && (m_tokens.name(open - 1) || m_tokens[open - 1] == ")" || m_tokens[open - 1] == "]")) {
          return element(expression(open, depth + 1));
        }

        if (open + 1 < index) {
          const auto type = expression(index, depth + 1);
          if (!type.empty()) {
            return "array<" + type + ">";
          }
        }

        return "array";
      }

      if (open && m_tokens.name(open - 1) && m_tokens[open - 1] != "return") {
        return expression(open, depth + 1);
      }

      return index > open + 1 ? expression(index, depth + 1) : std::string{};
    }

    if (word.empty()) {
      return {};
    }

    if (word.front() == '"' || word.front() == '\'' || word.front() == '`') {
      return "string";
    }

    if (word == "true" || word == "false") {
      return "bool";
    }

    if (std::isdigit(static_cast<unsigned char>(word.front()))) {
      return m_language == Language::JavaScript ? "number" : "int";
    }

    if (index > 0 && member(m_tokens[index - 1])) {
      const auto owner = expression(index - 1, depth + 1);
      return owner.empty() ? std::string{} : lookup(owner, word);
    }

    return lookup({}, word);
  }

  void local(std::string_view name, std::string type) {
    if (type.empty()) {
      return;
    }

    const auto declaration = type + " " + std::string(name);
    m_scopes.back().locals[std::string(name)] = {std::string(name), std::move(type), declaration};
  }

  void openScope(size_t open) {
    auto& scope = m_scopes.emplace_back();
    auto start = open;
    while (start && m_tokens[start - 1] != ";" && m_tokens[start - 1] != "{" && m_tokens[start - 1] != "}") {
      --start;
    }

    while (start < open && modifier(m_tokens[start])) {
      ++start;
    }

    if (m_tokens[start] == "class" || m_tokens[start] == "namespace" || m_tokens[start] == "interface") {
      const auto parent = std::ranges::find_if(m_scopes.rbegin(), m_scopes.rend(), [](const auto& frame) {
        return !frame.owner.empty();
      });

      scope.owner = qualify(parent == m_scopes.rend() ? std::string_view{} : parent->owner, m_tokens[start + 1]);
      if (m_tokens[start] != "namespace") {
        local("this", scope.owner);
      }

      return;
    }

    auto close = open;
    while (close > start && (m_tokens[close - 1] == "const" || m_tokens[close - 1] == "override" || m_tokens[close - 1] == "final")) {
      --close;
    }

    if (close == start || m_tokens[close - 1] != ")") {
      return;
    }

    const auto args = m_tokens.match(close - 1);
    if (args == none || args <= start || !m_tokens.name(args - 1) || m_language == Language::JavaScript) {
      return;
    }

    for (auto param = args + 1; param < close - 1; ++param) {
      if (param == args + 1 || m_tokens[param - 1] == ",") {
        auto name = param;
        auto type = declaredType(m_tokens, name);
        if (m_tokens.name(name)) {
          local(m_tokens[name], std::move(type));
        }
      }
    }
  }

  size_t expressionEnd(size_t start) const {
    auto end = start;
    for (; end < m_tokens.prefix; ++end) {
      const auto word = m_tokens[end];
      if (word == ";" || word == "," || word == "}") {
        break;
      }

      if (m_language == Language::JavaScript && end > start && !member(word)) {
        const auto& previous = m_tokens.words[end - 1];
        const auto begin = previous.offset + previous.word.size();
        if (m_source.substr(begin, m_tokens.words[end].offset - begin).contains('\n')) {
          break;
        }
      }

      if (word == "(" || word == "[" || word == "{") {
        const auto close = m_tokens.match(end);
        if (close == none || close >= m_tokens.prefix) {
          break;
        }

        end = close;
      }
    }

    return end;
  }

  void scopes() {
    m_scopes.emplace_back();
    for (size_t index = 0; index < m_tokens.prefix; ++index) {
      const auto word = m_tokens[index];
      if (word == "{") {
        const auto close = m_tokens.match(index);
        if (close < m_tokens.prefix) {
          index = close;
        } else {
          openScope(index);
        }

        continue;
      }

      if (word == "}" && m_scopes.size() > 1) {
        m_scopes.pop_back();
        continue;
      }

      if (!m_tokens.name(index)) {
        continue;
      }

      auto name = index;
      std::string type;
      if (m_language == Language::JavaScript) {
        if (word != "var" && word != "const" && word != "let") {
          continue;
        }

        ++name;
        type = "auto";
      } else {
        if (!startsDeclaration(m_tokens, index) || (index && m_tokens[index - 1] == "(" && (index < 2 || m_tokens[index - 2] != "for"))) {
          continue;
        }

        type = declaredType(m_tokens, name);
      }

      if (type.empty() || name >= m_tokens.prefix || !m_tokens.name(name) || m_tokens[name + 1] == "(") {
        continue;
      }

      if (type == "auto" && m_tokens[name + 1] == "=") {
        const auto end = expressionEnd(name + 2);
        type = end > name + 2 ? expression(end) : std::string{};
      }

      local(m_tokens[name], std::move(type));
      index = name;
    }
  }

  std::string_view m_source;
  const Tokens& m_tokens;
  const ScriptTypes& m_api;
  Language m_language;
  ScriptTypes m_draft;
  std::vector<Scope> m_scopes;
};
} // namespace

void ScriptTypes::add(std::string_view owner, std::string name, std::string type, std::string declaration) {
  if (name.empty()) {
    return;
  }

  if (declaration.empty()) {
    declaration = type + " " + name;
  }

  auto& members = m_scopes[std::string(owner)];
  members.try_emplace(name, Completion{name, std::move(type), std::move(declaration)});
}

void ScriptTypes::inherit(std::string name, std::string base) {
  if (!base.empty()) {
    m_bases.insert_or_assign(std::move(name), std::move(base));
  }
}

const Members& ScriptTypes::members(std::string_view owner) const {
  static const Members empty;
  const auto found = m_scopes.find(owner);
  return found == m_scopes.end() ? empty : found->second;
}

std::string_view ScriptTypes::base(std::string_view type) const {
  const auto found = m_bases.find(type);
  return found == m_bases.end() ? std::string_view{} : found->second;
}

void ScriptTypes::include(std::string_view source) {
  declarations(Tokens(source), *this);
}

glacier::ScriptResolution ScriptTypes::resolve(std::string_view source, size_t cursor) const {
  if (cursor > source.size() || (cursor < source.size() && (static_cast<unsigned char>(source[cursor]) & 0xc0) == 0x80)) {
    return {};
  }

  const Tokens tokens(source, cursor);
  if (tokens.ignored) {
    return {};
  }

  return Query(source, tokens, *this, m_language).result();
}
} // namespace ore::script
