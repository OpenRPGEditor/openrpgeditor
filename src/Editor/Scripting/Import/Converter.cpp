#include "Converter.hpp"
#include "Editor/Scripting/Bindings.hpp"

#include <lcf/rpg/eventcommand.h>
#include <lcf/rpg/movecommand.h>
#include <scriptstdstring/scriptstdstring.h>

#include <charconv>
#include <chrono>
#include <format>
#include <optional>
#include <unordered_map>

namespace ore::script {
namespace {
using Clock = std::chrono::steady_clock;

void message(const asSMessageInfo* info, std::string* error) {
  if (info->type == asMSGTYPE_ERROR) {
    *error += std::format("Line {}  {}\n", info->row, info->message);
  }
}

void timeout(asIScriptContext* context, Clock::time_point* deadline) {
  if (Clock::now() > *deadline) {
    context->Abort();
  }
}

std::string text(const Json& value) {
  return value.is_string() ? value.get<std::string>() : value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

int integer(const Json& value) {
  if (value.is_boolean()) {
    return value.get<bool>();
  }

  const auto str = text(value);
  if (str == "T") {
    return 1;
  }

  int number{};
  const auto [end, ec] = std::from_chars(str.data(), str.data() + str.size(), number);
  return ec == std::errc{} && end == str.data() + str.size() ? number : 0;
}

class Session {
public:
  Session(std::string engine, std::string space)
  : m_engine(std::move(engine))
  , m_space(std::move(space)) {}

  std::string engine() const {
    return m_engine;
  }

  std::string type() const {
    return m_type;
  }

  std::string command() const {
    return m_command;
  }

  std::string quote(const std::string& value) const {
    return Json(value).dump(-1, ' ', false, Json::error_handler_t::replace);
  }

  std::string json(const std::string& key) const {
    return m_item->contains(key) ? (*m_item)[key].dump(-1, ' ', false, Json::error_handler_t::replace) : "null";
  }

  std::string field(const std::string& key) const {
    return m_item->contains(key) ? text((*m_item)[key]) : "";
  }

  int number(const std::string& key) const {
    return m_item->contains(key) ? integer((*m_item)[key]) : 0;
  }

  int param(unsigned index) const {
    const auto it = m_item->find("parameters");
    return it != m_item->end() && it->is_array() && index < it->size() ? integer((*it)[index]) : 0;
  }

  void emit(const std::string& json) {
    auto output = Json::parse(json, nullptr, false);
    if (output.is_discarded()) {
      m_error = "Invalid JSON emitted by " + m_type;
    } else {
      m_output = std::move(output);
    }
  }

  Conversion run(Json data, std::string_view script) {
    std::unique_ptr<asIScriptEngine, decltype([](auto* engine) {
                      engine->ShutDownAndRelease();
                    })>
        engine(asCreateScriptEngine());
    if (!engine || engine->SetMessageCallback(asFUNCTION(message), &m_error, asCALL_CDECL) < 0 || engine->SetEngineProperty(asEP_INIT_GLOBAL_VARS_AFTER_BUILD, false) < 0) {
      return {{}, "Cannot initialize conversion engine"};
    }

    RegisterStdString(engine.get());
    Bindings api(*engine, m_space);
    api.method("engine", *this, &Session::engine)
        .method("type", *this, &Session::type)
        .method("command", *this, &Session::command)
        .method("quote", *this, &Session::quote)
        .method("json", *this, &Session::json)
        .method("field", *this, &Session::field)
        .method("number", *this, &Session::number)
        .method("param", *this, &Session::param)
        .method("emit", *this, &Session::emit);
    if (!api.valid()) {
      return {{}, api.error()};
    }

    m_module = engine->GetModule("import", asGM_ALWAYS_CREATE);
    if (!m_module || script.empty() || m_module->AddScriptSection("import", script.data(), script.size()) < 0 || m_module->Build() < 0) {
      return {{}, m_error.empty() ? "Invalid conversion script" : m_error};
    }

    std::unique_ptr<asIScriptContext, decltype([](auto* ctx) {
                      ctx->Release();
                    })>
        context(engine->CreateContext());
    auto deadline = Clock::now() + std::chrono::seconds(5);
    if (!context || context->SetLineCallback(asFUNCTION(timeout), &deadline, asCALL_CDECL) < 0 || m_module->ResetGlobalVars(context.get()) < 0) {
      return {{}, "Cannot initialize conversion script"};
    }

    visit(data, *context);
    if (!m_error.empty()) {
      return {{}, m_error};
    }

    return {std::move(data), {}};
  }

private:
  asIScriptFunction* hook(const std::string& name) {
    auto [it, added] = m_hooks.try_emplace(name);
    if (added) {
      it->second = m_module->GetFunctionByDecl(("void convert_" + name + "()").c_str());
    }

    return it->second;
  }

  void visit(Json& data, asIScriptContext& context) {
    if (!data.is_structured() || !m_error.empty()) {
      return;
    }

    if (data.is_array()) {
      Json expanded = Json::array();
      bool changed = false;
      for (auto& child : data) {
        const bool command = child.is_object() && child.contains("$type") &&
                             (child["$type"] == "EventCommand" || child["$type"] == "MoveCommand" || child["$type"] == "RPG::EventCommand" || child["$type"] == "RPG::MoveCommand");
        visit(child, context);
        if (command && child.is_array()) {
          if (!changed) {
            for (auto& previous : data) {
              if (&previous == &child) {
                break;
              }

              expanded.push_back(std::move(previous));
            }

            changed = true;
          }

          for (auto& item : child) {
            expanded.push_back(std::move(item));
          }
        } else if (changed) {
          expanded.push_back(std::move(child));
        }
      }

      if (changed) {
        data = std::move(expanded);
      }

      return;
    }

    for (auto& child : data) {
      visit(child, context);
    }

    if (!m_error.empty() || !data.contains("$type")) {
      return;
    }

    m_item = &data;
    m_type = data["$type"].get<std::string>();
    data.erase("$type");
    m_command.clear();
    std::string key = m_type;
    for (char& c : key) {
      if (!std::isalnum(static_cast<unsigned char>(c))) {
        c = '_';
      }
    }

    if (key.starts_with("RPG__")) {
      key.erase(0, 5);
    }

    const bool move = key == "MoveCommand";
    if (move || key == "EventCommand") {
      const auto code = number(move && m_space == "lcf" ? "command_id" : "code");
      const char* tag = nullptr;
      if (m_space == "lcf") {
        tag = move ? lcf::rpg::MoveCommand::kCodeTags.tag(code) : lcf::rpg::EventCommand::kCodeTags.tag(code);
      }

      m_command = tag ? tag : std::to_string(code);
    }

    auto* fn = m_command.empty() ? nullptr : hook(key + "_" + m_command);
    if (!fn) {
      fn = hook(key);
    }

    if (!fn) {
      fn = hook("default");
    }

    if (!fn) {
      return;
    }

    m_output.reset();
    if (context.Prepare(fn) < 0 || context.Execute() != asEXECUTION_FINISHED) {
      m_error = std::format("Conversion failed or timed out in {}", fn->GetName());
      return;
    }

    if (m_output) {
      data = std::move(*m_output);
    }
  }

  std::string m_engine;
  std::string m_space;
  std::string m_type;
  std::string m_command;
  std::string m_error;
  Json m_empty;
  const Json* m_item = &m_empty;
  std::optional<Json> m_output;
  asIScriptModule* m_module{};
  std::unordered_map<std::string, asIScriptFunction*> m_hooks;
};
} // namespace

Conversion convertLcf(Json record, std::string_view script, bool is2003) {
  Session session(is2003 ? "2003" : "2000", "lcf");
  return session.run(std::move(record), script);
}

Conversion convert(const std::filesystem::path& path, std::string_view script, std::string_view encoding, bool is2003) {
  auto ext = path.extension().string();
  std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
    return char(std::tolower(c));
  });

  const std::string format = ext == ".rxdata" ? "XP" : ext == ".rvdata" ? "VX" : ext == ".rvdata2" ? "Ace" : "";
  auto source = format.empty() ? readLcf(path, encoding, is2003) : readMarshal(path);
  if (!source) {
    return source;
  }

  if (format.empty()) {
    return convertLcf(std::move(source.data), script, is2003);
  }

  Session session(format, "rgss");
  return session.run(std::move(source.data), script);
}
} // namespace ore::script
