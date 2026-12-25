#pragma once

// Development-only connection from the editor to a running RPG Maker test play.
//
// The editor launches NW.js with `--remote-debugging-port=<port>`; nothing in
// the project changes. GameInspector then:
//   1. finds the game page through http://127.0.0.1:<port>/json/list (retrying
//      while NW.js starts up),
//   2. opens that page's Chrome DevTools Protocol WebSocket (WebSocketClient /
//      libcurl),
//   3. injects js/ore_inspector.js into the running page and registers it for
//      every future document, so F5 reloads keep working, and
//   4. relays requests to the library, and its events, console output and
//      uncaught exceptions back to the editor.
//
// Single-threaded like WebSocketClient: call poll() every frame; every handler
// runs inside poll(). Never blocks.

#include "Editor/Debug/WebSocketClient.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ws {

class GameInspector {
public:
  enum class State {
    Idle,        // Not started, stopped, or disconnected
    Discovering, // Polling the DevTools port for the game page
    Connecting,  // Opening the page's DevTools WebSocket
    Injecting,   // Connected; waiting for the library to report "ready" (also during reloads)
    Ready,       // request() can be used
  };

  struct Options {
    std::uint16_t debugPort = 0;
    // Contents of ore_inspector.js (see OreInspectorScript.hpp, generated at build time).
    std::string librarySource;
    // The DevTools target whose URL contains this is the game. NW.js also lists
    // a background page; RPG Maker's page is index.html.
    std::string pageUrlContains = "index.html";
    // Keep looking for the game page this long (NW.js takes a moment to start).
    std::chrono::milliseconds discoveryTimeout{30000};
    std::chrono::milliseconds retryInterval{250};
    // A request the page hasn't answered within this time fails.
    std::chrono::milliseconds requestTimeout{10000};
  };

  // On success `error` is empty and `result` holds the value. On failure `result` is null.
  using ResponseHandler = std::function<void(const nlohmann::json& result, std::string_view error)>;
  // Runs once the library is ready, and again after every page reload
  // (subscriptions don't survive a reload; re-subscribe here).
  using ReadyHandler = std::function<void()>;
  // "switch" {id, value}, "variable" {id, value}, "selfSwitch" {key, value},
  // "state" {scene, mapId, player{x, y, direction}}, or custom events from
  // OREInspector.emit().
  using EventHandler = std::function<void(std::string_view event, const nlohmann::json& params)>;
  // level: console method ("log", "warn", "error", ...) or "exception" for uncaught errors.
  using ConsoleHandler = std::function<void(std::string_view level, std::string_view text)>;
  // The game closed, crashed, or couldn't be reached. Not called for stop().
  using DisconnectHandler = std::function<void(std::string_view reason)>;

  GameInspector();
  ~GameInspector();
  GameInspector(const GameInspector&) = delete;
  GameInspector& operator=(const GameInspector&) = delete;
  GameInspector(GameInspector&&) = delete;
  GameInspector& operator=(GameInspector&&) = delete;

  // Starts looking for the game; returns immediately. False if the options are unusable.
  bool start(Options options);
  // Disconnects without calling the disconnect handler. Pending requests fail
  // (their handlers run with an error). Destroying the inspector also
  // disconnects, but calls no handlers at all.
  void stop();
  void poll();

  // Calls OREInspector.handle(method, params) in the game. False (and the
  // handler isn't called) unless the state is Ready.
  bool request(std::string_view method, const nlohmann::json& params = nlohmann::json::object(), ResponseHandler handler = {});
  // Runs arbitrary JavaScript in the game page and returns its value (promises
  // are awaited). Works once connected, even while the library is reloading.
  bool evaluate(std::string_view expression, ResponseHandler handler = {});

  [[nodiscard]] State state() const {
    return m_state;
  }

  [[nodiscard]] bool isReady() const {
    return m_state == State::Ready;
  }

  [[nodiscard]] const std::string& lastError() const {
    return m_lastError;
  }

  void setReadyHandler(ReadyHandler handler) {
    m_onReady = std::move(handler);
  }

  void setEventHandler(EventHandler handler) {
    m_onEvent = std::move(handler);
  }

  void setConsoleHandler(ConsoleHandler handler) {
    m_onConsole = std::move(handler);
  }

  void setDisconnectHandler(DisconnectHandler handler) {
    m_onDisconnect = std::move(handler);
  }

private:
  using Clock = std::chrono::steady_clock;
  // Receives the raw CDP response (or {"error":{"message":...}} if it never came).
  using CdpHandler = std::function<void(const nlohmann::json& message)>;

  struct Pending {
    CdpHandler handler;
    Clock::time_point sent;
  };

  void startHttpRequest();
  void cleanupHttp();
  void pollDiscovery();
  void handleTargets(std::string_view body);
  void sendCdp(std::string_view method, nlohmann::json params, CdpHandler handler = {});
  void handleCdpMessage(std::string_view text);
  void evaluateRaw(std::string expression, ResponseHandler handler, bool parseHandleResult);
  void failAll(std::string_view reason);
  void disconnect(std::string_view reason);

  Options m_options;
  State m_state = State::Idle;
  WebSocketClient m_socket;

  // Target discovery: a plain HTTP GET through the curl multi interface.
  CURLM* m_httpMulti = nullptr;
  CURL* m_httpEasy = nullptr;
  std::string m_httpBody;
  Clock::time_point m_discoveryStarted{};
  Clock::time_point m_nextAttempt{};

  std::uint64_t m_nextId = 1;
  std::unordered_map<std::uint64_t, Pending> m_pending;
  std::string m_lastError;

  ReadyHandler m_onReady;
  EventHandler m_onEvent;
  ConsoleHandler m_onConsole;
  DisconnectHandler m_onDisconnect;
};

} // namespace ws
