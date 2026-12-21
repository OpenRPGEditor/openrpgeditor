#pragma once

// A non-blocking WebSocket client on top of libcurl (>= 8.11, built with
// WebSocket support, which is the default since 8.11).
//
// libcurl provides TCP, TLS (wss://), proxies and the HTTP upgrade; this class
// adds what a long-lived message connection needs on top: a state machine,
// message reassembly, a send queue that survives partial writes, the close
// handshake and timeouts.
//
// Design:
//  * Single-threaded and non-blocking. Nothing happens until you call poll(),
//    typically once per frame from the main loop, and every handler runs inside
//    poll() on that thread, so handlers can touch application state directly.
//    The class is not thread-safe; use it from one thread.
//  * Handlers may call send() and close() but must not destroy the client.
//  * Pings from the server are answered by libcurl automatically.
//  * curl_global_init() is called once on first use. If the application already
//    calls it (or calls curl_global_cleanup() at exit), that is fine: libcurl
//    reference-counts it.

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

typedef void CURL;
typedef void CURLM;
struct curl_slist;

namespace ws {

// Close status codes (RFC 6455 section 7.4.1).
enum class CloseCode : std::uint16_t {
  Normal = 1000,
  GoingAway = 1001,
  ProtocolError = 1002,
  UnsupportedData = 1003,
  NoStatus = 1005, // Never sent; reported when the peer's close frame had no code.
  Abnormal = 1006, // Never sent; reported when the connection failed or dropped without a close frame.
  InvalidPayload = 1007,
  PolicyViolation = 1008,
  MessageTooBig = 1009,
  InternalError = 1011,
};

class WebSocketClient {
public:
  enum class State {
    Disconnected, // Not connected (initial state, and after the close handler ran)
    Connecting,   // TCP connect / TLS / HTTP upgrade in progress
    Open,         // Messages flow both ways
    Closing,      // Close handshake in progress
  };

  struct Options {
    // ws:// or wss:// URL, e.g. "ws://127.0.0.1:43117/inspect?token=abc".
    std::string url;
    // Extra request headers for the upgrade, e.g. "Authorization: Bearer ...".
    std::vector<std::string> headers;
    // Connect + upgrade must finish within this time.
    std::chrono::milliseconds connectTimeout{5000};
    // How long to wait for the server's close frame after sending ours.
    std::chrono::milliseconds closeTimeout{2000};
    // Send a ping after this much silence from the server; 0 disables.
    std::chrono::milliseconds pingInterval{0};
    // Treat the connection as dead after this much silence; 0 disables. Use with
    // pingInterval so a healthy server always has something to answer.
    std::chrono::milliseconds idleTimeout{0};
    // Largest message accepted (after reassembly); bigger ones close with 1009.
    std::size_t maxMessageSize = 64 * 1024 * 1024;
    // Unsent data allowed before send() fails and the connection is dropped.
    std::size_t maxPendingSendBytes = 64 * 1024 * 1024;
    // For wss:// with self-signed certificates in development only.
    bool verifyPeer = true;
    // Print libcurl's debug output to stderr.
    bool verbose = false;
  };

  using OpenHandler = std::function<void()>;
  // `payload` is only valid for the duration of the call.
  using MessageHandler = std::function<void(std::string_view payload, bool binary)>;
  // Runs once for every connect() that got past the initial checks, however it
  // ended: the server's close code, the code we closed with if it never
  // answered, or 1006 (Abnormal) if the connection failed or dropped.
  using CloseHandler = std::function<void(std::uint16_t code, std::string_view reason)>;
  // Diagnostics: connection failures, protocol problems.
  using ErrorHandler = std::function<void(std::string_view message)>;

  WebSocketClient();
  ~WebSocketClient();
  WebSocketClient(const WebSocketClient&) = delete;
  WebSocketClient& operator=(const WebSocketClient&) = delete;
  WebSocketClient(WebSocketClient&&) = delete;
  WebSocketClient& operator=(WebSocketClient&&) = delete;

  // Starts connecting; returns immediately. Returns false (and sets lastError())
  // only if the request couldn't be started at all. Drops any current connection
  // without a close handshake.
  bool connect(const Options& options);

  // Drives the connection: finishes connecting, sends queued data, receives and
  // dispatches messages, and handles timeouts. Never blocks.
  void poll();

  // Queue a message. Returns false if the connection isn't open or the send
  // queue is over maxPendingSendBytes (the connection is then dropped).
  bool sendText(std::string_view text);
  bool sendBinary(std::string_view data);
  bool ping(std::string_view payload = {});

  // Starts the close handshake. The close handler runs when it finishes.
  void close(CloseCode code = CloseCode::Normal, std::string_view reason = {});
  void close(std::uint16_t code, std::string_view reason = {});
  // Drops the connection immediately. The close handler runs with 1006.
  void abort();

  [[nodiscard]] State state() const {
    return m_state;
  }

  [[nodiscard]] bool isOpen() const {
    return m_state == State::Open;
  }

  [[nodiscard]] const std::string& lastError() const {
    return m_lastError;
  }

  [[nodiscard]] std::size_t pendingSendBytes() const;

  void setOpenHandler(OpenHandler handler) {
    m_onOpen = std::move(handler);
  }

  void setMessageHandler(MessageHandler handler) {
    m_onMessage = std::move(handler);
  }

  void setCloseHandler(CloseHandler handler) {
    m_onClose = std::move(handler);
  }

  void setErrorHandler(ErrorHandler handler) {
    m_onError = std::move(handler);
  }

private:
  using Clock = std::chrono::steady_clock;

  struct Outgoing {
    unsigned flags;
    std::string data;
    std::size_t offset = 0;
  };

  void pollConnect();
  void pollReceive();
  void flushSend();
  void checkTimers();
  void handleFrameChunk(int flags, std::string_view chunk, bool frameDone);
  void handleClose(std::string_view payload);
  bool queue(unsigned flags, std::string_view data);
  void fail(std::string_view message);
  void finish(std::uint16_t code, std::string_view reason);
  void cleanupHandles();
  void reportError(std::string_view message);

  Options m_options;
  CURLM* m_multi = nullptr;
  CURL* m_easy = nullptr;
  curl_slist* m_headerList = nullptr;
  char m_errorBuffer[256]{};

  State m_state = State::Disconnected;
  std::deque<Outgoing> m_sendQueue;
  std::size_t m_pendingBytes = 0;

  std::string m_message;      // Data message being reassembled
  int m_messageFlags = 0;     // CURLWS_TEXT or CURLWS_BINARY of that message
  bool m_inMessage = false;   // A fragmented message is in progress
  std::string m_controlFrame; // Control frame (close) being received
  bool m_discarding = false;  // Rest of an oversized message is being dropped

  bool m_closeSent = false;
  bool m_closeReceived = false;
  std::uint16_t m_closeCode = static_cast<std::uint16_t>(CloseCode::Abnormal);
  std::string m_closeReason;
  std::uint16_t m_ourCloseCode = static_cast<std::uint16_t>(CloseCode::Normal);
  std::string m_ourCloseReason;

  Clock::time_point m_lastReceived{};
  Clock::time_point m_lastPing{};
  Clock::time_point m_closeStarted{};

  std::string m_lastError;

  OpenHandler m_onOpen;
  MessageHandler m_onMessage;
  CloseHandler m_onClose;
  ErrorHandler m_onError;
};

} // namespace ws
