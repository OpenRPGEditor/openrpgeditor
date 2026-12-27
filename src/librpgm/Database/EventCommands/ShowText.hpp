#pragma once
#include "Database/EventCommands/CloneContinuations.hpp"
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct NextTextCommand final : IEventCommand {
  NextTextCommand() = default;
  NextTextCommand(const std::optional<int>& _indent, const nlohmann::ordered_json& parameters);

  explicit NextTextCommand(const std::optional<int>& indent) {
    setIndent(indent.value());
  }

  ~NextTextCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Next_Text;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;

  [[nodiscard]] std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<NextTextCommand>(*this);
  }

  std::string text;

  void visitReferences(CommandReference& ref) override {
    ref.message(text);
  }
};

struct ShowTextCommand final : IEventCommand {
  ShowTextCommand() = default;
  ShowTextCommand(const std::optional<int>& _indent, const nlohmann::ordered_json& parameters);
  ~ShowTextCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Show_Text;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  [[nodiscard]] std::shared_ptr<IEventCommand> clone() const override {
    auto result = std::make_shared<ShowTextCommand>(*this);
    rpgm::cloneContinuations(result->text);
    return result;
  }

  void addText(NextTextCommand* nextText) {
    text.emplace_back(nextText);
  }

  void adjustIndent(const int offset) override {
    int originalIndent = this->indent().value();

    this->setIndent(originalIndent + offset);

    if (!text.empty()) {
      for (const auto& nextText : text) {
        nextText->setIndent(originalIndent + offset);
      }
    }
    // if (this->indent()) {
    //   this->setIndent(originalIndent + offset);
    // } else {
    //  m_indent.emplace(0);
    //}
    setModified();
  }

  std::string faceImage;
  std::optional<std::string> speaker;
  int faceIndex{0};
  TextBackground background = TextBackground::Window;
  TextWindowPosition position = TextWindowPosition::Bottom;
  std::vector<std::shared_ptr<NextTextCommand>> text;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    std::string result;
    for (const auto& cmd : text) {
      result += (!result.empty() ? "\n" : "") + cmd->text;
    }

    std::vector<std::string> values{faceImage, std::move(result)};
    if (speaker) {
      values.push_back(*speaker);
    }

    return values;
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    std::vector<std::string> names{"faceImage", "text"};
    if (speaker) {
      names.emplace_back("speaker");
    }

    return names;
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    if (speaker) {
      ref.message(*speaker);
    }

    ref.children(text);
  }
};
