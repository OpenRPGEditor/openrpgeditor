#include "GameInspector.hpp"

#include <curl/curl.h>

#include <format>

namespace ws {
namespace {

constexpr std::string_view kBinding = "__oreInspectorEmit";

std::size_t appendBody(char* data, const std::size_t size, const std::size_t count, void* user) {
  static_cast< std::string* >(user)->append(data, size * count);
  return size * count;
}

// Like json::value(), but falls back to the default when the field is missing
// *or* not a string, instead of throwing. Everything here comes from the page,
// which may be in any state (or call OREInspector.emit() with anything).
std::string stringField(const nlohmann::json& object, const char* key, const char* fallback) {
  if (!object.is_object()) {
    return fallback;
  }
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get< std::string >() : std::string(fallback);
}

// Text of one console argument (a CDP RemoteObject).
std::string argumentText(const nlohmann::json& arg) {
  if (arg.is_object() && arg.contains("value")) {
    return arg["value"].is_string() ? arg["value"].get< std::string >() : arg["value"].dump();
  }
  return stringField(arg, "description", stringField(arg, "unserializableValue", stringField(arg, "type", "?").c_str()).c_str());
}

// Joins console.* arguments the way DevTools shows them: a string first
// argument is a format string (%s %d %i %f %o %O consume an argument, %c
// consumes a CSS argument and prints nothing, %% is a literal %), and any
// arguments left over are appended separated by spaces.
std::string consoleText(const nlohmann::json& args) {
  std::string text;
  if (!args.is_array() || args.empty()) {
    return text;
  }
  std::size_t next = 1;
  const auto& first = args[0];
  if (first.is_object() && first.contains("value") && first["value"].is_string()) {
    const std::string format = first["value"].get< std::string >();
    for (std::size_t i = 0; i < format.size(); ++i) {
      if (format[i] != '%' || i + 1 >= format.size()) {
        text += format[i];
        continue;
      }
      const char spec = format[i + 1];
      if (spec == '%') {
        text += '%';
        ++i;
      } else if (spec == 'c') {
        ++next; // CSS styling: consumed, not printed
        ++i;
      } else if (std::string_view("sdifoO").find(spec) != std::string_view::npos) {
        if (next < args.size()) {
          std::string value = argumentText(args[next++]);
          if (spec == 'd' || spec == 'i') {
            const auto dot = value.find('.');
            if (dot != std::string::npos) {
              value.erase(dot);
            }
          }
          text += value;
        } else {
          text += format.substr(i, 2);
        }
        ++i;
      } else {
        text += '%';
      }
    }
  } else {
    text = argumentText(first);
  }
  for (; next < args.size(); ++next) {
    text += ' ';
    text += argumentText(args[next]);
  }
  return text;
}

// Message of a CDP exceptionDetails object.
std::string exceptionText(const nlohmann::json& details, const char* fallback) {
  const std::string text = stringField(details, "text", fallback);
  return details.is_object() && details.contains("exception")
             ? stringField(details["exception"], "description", text.c_str())
             : text;
}

std::string jsString(const std::string_view text) {
  return nlohmann::json(std::string(text)).dump();
}

} // namespace

GameInspector::GameInspector() {
  m_socket.setOpenHandler([this] {
    m_state = State::Injecting;
    sendCdp("Runtime.enable", nlohmann::json::object());
    sendCdp("Runtime.addBinding", {{"name", kBinding}});
    // Runs before the game's scripts on every future document (F5 reloads);
    // the library waits for the load event itself. Chromium only applies these
    // scripts while the Page domain is enabled.
    sendCdp("Page.enable", nlohmann::json::object());
    sendCdp("Page.addScriptToEvaluateOnNewDocument", {{"source", m_options.librarySource}});
    // And now, for the page that's already running.
    sendCdp("Runtime.evaluate", {{"expression", m_options.librarySource}, {"returnByValue", true}},
            [this](const nlohmann::json& message) {
              if (message.contains("error") ||
                  (message.contains("result") && message["result"].contains("exceptionDetails"))) {
                m_lastError = std::format("Couldn't inject ore_inspector.js: {}", message.dump());
                if (m_onConsole) {
                  m_onConsole("exception", m_lastError);
                }
              }
            });
  });
  m_socket.setMessageHandler([this](const std::string_view payload, const bool binary) {
    if (!binary) {
      handleCdpMessage(payload);
    }
  });
  m_socket.setCloseHandler([this](const std::uint16_t code, const std::string_view reason) {
    if (m_state != State::Idle) {
      disconnect(reason.empty() ? std::format("Connection closed ({})", code)
                                : std::string(reason));
    }
  });
  m_socket.setErrorHandler(
      [this](const std::string_view message) { m_lastError = std::string(message); });
}

GameInspector::~GameInspector() {
  // Never call back into the owner from the destructor: whatever the handlers
  // capture may already be destroyed. Pending requests are dropped silently.
  m_onDisconnect = nullptr;
  m_onReady = nullptr;
  m_onEvent = nullptr;
  m_onConsole = nullptr;
  m_pending.clear();
  stop();
}

bool GameInspector::start(Options options) {
  stop();
  if (options.debugPort == 0 || options.librarySource.empty()) {
    m_lastError = "GameInspector needs a debug port and the ore_inspector.js source";
    return false;
  }
  m_options = std::move(options);
  m_lastError.clear();
  m_state = State::Discovering;
  m_discoveryStarted = Clock::now();
  m_nextAttempt = m_discoveryStarted;
  return true;
}

void GameInspector::stop() {
  cleanupHttp();
  const bool wasActive = m_state != State::Idle;
  m_state = State::Idle;
  failAll("Inspector stopped");
  if (wasActive) {
    m_socket.abort();
  }
}

void GameInspector::cleanupHttp() {
  if (m_httpEasy) {
    curl_multi_remove_handle(m_httpMulti, m_httpEasy);
    curl_easy_cleanup(m_httpEasy);
    m_httpEasy = nullptr;
  }
  if (m_httpMulti) {
    curl_multi_cleanup(m_httpMulti);
    m_httpMulti = nullptr;
  }
}

void GameInspector::poll() {
  switch (m_state) {
  case State::Idle:
    return;
  case State::Discovering:
    pollDiscovery();
    return;
  default:
    break;
  }

  m_socket.poll();

  // Expire requests the page never answered (e.g. the game is stuck in a loop).
  const auto now = Clock::now();
  for (auto it = m_pending.begin(); it != m_pending.end();) {
    if (now - it->second.sent > m_options.requestTimeout) {
      auto handler = std::move(it->second.handler);
      it = m_pending.erase(it);
      if (handler) {
        handler({{"error", {{"message", "Request timed out"}}}});
      }
    } else {
      ++it;
    }
  }
}

// ---------------------------------------------------------------------------
// Discovery: GET /json/list until the game page shows up
// ---------------------------------------------------------------------------
void GameInspector::startHttpRequest() {
  m_httpMulti = curl_multi_init();
  m_httpEasy = curl_easy_init();
  m_httpBody.clear();
  const std::string url = std::format("http://127.0.0.1:{}/json/list", m_options.debugPort);
  curl_easy_setopt(m_httpEasy, CURLOPT_URL, url.c_str());
  curl_easy_setopt(m_httpEasy, CURLOPT_WRITEFUNCTION, appendBody);
  curl_easy_setopt(m_httpEasy, CURLOPT_WRITEDATA, &m_httpBody);
  curl_easy_setopt(m_httpEasy, CURLOPT_TIMEOUT_MS, 2000L);
  curl_easy_setopt(m_httpEasy, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(m_httpEasy, CURLOPT_NOPROXY, "*");
  curl_multi_add_handle(m_httpMulti, m_httpEasy);
}

void GameInspector::pollDiscovery() {
  const auto now = Clock::now();
  if (!m_httpEasy) {
    if (now - m_discoveryStarted > m_options.discoveryTimeout) {
      disconnect(std::format(
          "No game page on debug port {} after {} s{}", m_options.debugPort,
          std::chrono::duration_cast< std::chrono::seconds >(m_options.discoveryTimeout).count(),
          m_lastError.empty() ? "" : " (" + m_lastError + ")"));
      return;
    }
    if (now < m_nextAttempt) {
      return;
    }
    startHttpRequest();
  }

  int running = 0;
  curl_multi_perform(m_httpMulti, &running);
  int remaining = 0;
  while (const CURLMsg* message = curl_multi_info_read(m_httpMulti, &remaining)) {
    if (message->msg != CURLMSG_DONE) {
      continue;
    }
    const CURLcode result = message->data.result;
    long status = 0;
    curl_easy_getinfo(m_httpEasy, CURLINFO_RESPONSE_CODE, &status);
    cleanupHttp();
    m_nextAttempt = Clock::now() + m_options.retryInterval;
    if (result != CURLE_OK || status != 200) {
      // The game is most likely still starting up.
      m_lastError =
          result != CURLE_OK ? curl_easy_strerror(result) : std::format("HTTP {}", status);
      return;
    }
    handleTargets(m_httpBody);
    return;
  }
}

void GameInspector::handleTargets(const std::string_view body) {
  const auto targets = nlohmann::json::parse(body, nullptr, false);
  if (!targets.is_array()) {
    m_lastError = "Unexpected /json/list response";
    return;
  }
  for (const auto& target : targets) {
    if (stringField(target, "type", "") != "page" || !target.contains("webSocketDebuggerUrl")) {
      continue;
    }
    const auto url = stringField(target, "url", "");
    if (url.find(m_options.pageUrlContains) == std::string::npos) {
      continue;
    }
    const auto endpoint = target["webSocketDebuggerUrl"].get< std::string >();
    m_state = State::Connecting;
    ws::WebSocketClient::Options socketOptions;
    socketOptions.url = endpoint;
    socketOptions.maxMessageSize = 256 * 1024 * 1024; // Whole-state dumps can be large
    if (!m_socket.connect(socketOptions)) {
      disconnect(m_socket.lastError());
    }
    return;
  }
  m_lastError = "Game page not listed yet";
}

// ---------------------------------------------------------------------------
// DevTools protocol
// ---------------------------------------------------------------------------
void GameInspector::sendCdp(const std::string_view method, nlohmann::json params,
                            CdpHandler handler) {
  const std::uint64_t id = m_nextId++;
  const nlohmann::json message = {{"id", id}, {"method", method}, {"params", std::move(params)}};
  if (handler) {
    m_pending.emplace(id, Pending{std::move(handler), Clock::now()});
  }
  m_socket.sendText(message.dump());
}

void GameInspector::handleCdpMessage(const std::string_view text) {
  const auto message = nlohmann::json::parse(text, nullptr, false);
  if (!message.is_object()) {
    return;
  }

  if (message.contains("id")) {
    if (!message["id"].is_number_unsigned()) {
      return;
    }
    const auto it = m_pending.find(message["id"].get< std::uint64_t >());
    if (it != m_pending.end()) {
      auto handler = std::move(it->second.handler);
      m_pending.erase(it);
      handler(message);
    }
    return;
  }

  const auto method = stringField(message, "method", "");
  const auto& params = message.contains("params") ? message["params"] : nlohmann::json::object();
  if (method == "Runtime.bindingCalled" && stringField(params, "name", "") == kBinding) {
    const auto payload = nlohmann::json::parse(stringField(params, "payload", ""), nullptr, false);
    if (!payload.is_object()) {
      return;
    }
    const auto event = stringField(payload, "event", "");
    if (event == "ready") {
      m_state = State::Ready;
      if (m_onReady) {
        m_onReady();
      }
    } else if (m_onEvent) {
      m_onEvent(event, payload.contains("params") ? payload["params"] : nlohmann::json::object());
    }
  } else if (method == "Runtime.consoleAPICalled" && m_onConsole) {
    m_onConsole(stringField(params, "type", "log"),
                consoleText(params.is_object() && params.contains("args")
                                ? params["args"]
                                : nlohmann::json::array()));
  } else if (method == "Runtime.exceptionThrown" && m_onConsole) {
    const auto details = params.is_object() && params.contains("exceptionDetails")
                             ? params["exceptionDetails"]
                             : nlohmann::json::object();
    const auto text = exceptionText(details, "Uncaught exception");
    m_onConsole("exception", text);
  } else if (method == "Runtime.executionContextsCleared") {
    // Page reload: pending page calls are gone, and the library re-installs
    // itself (addScriptToEvaluateOnNewDocument) and announces "ready" again.
    if (m_state == State::Ready) {
      m_state = State::Injecting;
    }
    failAll("Page reloaded");
  } else if (method == "Inspector.detached" || method == "Inspector.targetCrashed") {
    disconnect(method == "Inspector.targetCrashed" ? "Game crashed"
                                                   : stringField(params, "reason", "Detached"));
  }
}

bool GameInspector::request(const std::string_view method, const nlohmann::json& params,
                            ResponseHandler handler) {
  if (m_state != State::Ready) {
    return false;
  }
  evaluateRaw(std::format("OREInspector.handle({}, {})", jsString(method), params.dump()),
              std::move(handler), true);
  return true;
}

bool GameInspector::evaluate(const std::string_view expression, ResponseHandler handler) {
  if (m_state != State::Ready && m_state != State::Injecting) {
    return false;
  }
  evaluateRaw(std::string(expression), std::move(handler), false);
  return true;
}

void GameInspector::evaluateRaw(std::string expression, ResponseHandler handler,
                                const bool parseHandleResult) {
  sendCdp("Runtime.evaluate",
          {{"expression", std::move(expression)},
           {"returnByValue", true},
           {"awaitPromise", !parseHandleResult}},
          [handler = std::move(handler), parseHandleResult](const nlohmann::json& message) {
            if (!handler) {
              return;
            }
            if (message.contains("error")) {
              handler(nullptr, stringField(message["error"], "message", "DevTools error"));
              return;
            }
            const auto result =
                message.is_object() && message.contains("result") && message["result"].is_object()
                    ? message["result"]
                    : nlohmann::json::object();
            if (result.contains("exceptionDetails")) {
              const auto& details = result["exceptionDetails"];
              const auto text = exceptionText(details, "Exception");
              handler(nullptr, text);
              return;
            }
            const auto value = result.contains("result") && result["result"].is_object() &&
                                       result["result"].contains("value")
                                   ? result["result"]["value"]
                                   : nlohmann::json();
            if (!parseHandleResult) {
              handler(value, {});
              return;
            }
            // OREInspector.handle() returns a JSON string.
            const auto reply = value.is_string() ? nlohmann::json::parse(value.get< std::string >(),
                                                                         nullptr, false)
                                                 : nlohmann::json();
            if (!reply.is_object()) {
              handler(nullptr, "Malformed reply from ore_inspector.js");
            } else if (reply.contains("error")) {
              handler(nullptr, stringField(reply["error"], "message", "Error"));
            } else {
              handler(reply.contains("result") ? reply["result"] : nlohmann::json(), {});
            }
          });
}

void GameInspector::failAll(const std::string_view reason) {
  auto pending = std::move(m_pending);
  m_pending.clear();
  for (auto& [id, entry] : pending) {
    if (entry.handler) {
      entry.handler({{"error", {{"message", std::string(reason)}}}});
    }
  }
}

void GameInspector::disconnect(const std::string_view reason) {
  if (m_state == State::Idle) {
    return;
  }
  const std::string reasonCopy(reason);
  m_lastError = reasonCopy;
  cleanupHttp();
  m_state = State::Idle;
  failAll(reasonCopy);
  m_socket.abort();
  if (m_onDisconnect) {
    m_onDisconnect(reasonCopy);
  }
}

} // namespace ws
