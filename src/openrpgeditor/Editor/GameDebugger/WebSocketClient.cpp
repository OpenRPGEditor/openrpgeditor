#include "WebSocketClient.hpp"

#include <curl/curl.h>

#include <format>
#include <mutex>

namespace ws {
namespace {

void ensureCurlInitialized() {
  static std::once_flag once;
  std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

bool isSendableCloseCode(const std::uint16_t code) {
  return (code >= 1000 && code <= 1003) || (code >= 1007 && code <= 1014) ||
         (code >= 3000 && code <= 4999);
}

// Longest prefix of `text` of at most `limit` bytes that doesn't split a UTF-8 sequence.
std::string_view truncateUtf8(std::string_view text, std::size_t limit) {
  if (text.size() <= limit) {
    return text;
  }
  while (limit > 0 && (static_cast< unsigned char >(text[limit]) & 0xC0) == 0x80) {
    --limit;
  }
  return text.substr(0, limit);
}

std::string closePayload(const std::uint16_t code, const std::string_view reason) {
  std::string payload;
  if (code == static_cast< std::uint16_t >(CloseCode::NoStatus)) {
    return payload; // "No status" is expressed by an empty close frame
  }
  payload.push_back(static_cast< char >(code >> 8));
  payload.push_back(static_cast< char >(code & 0xFF));
  payload += truncateUtf8(reason, 123);
  return payload;
}

} // namespace

WebSocketClient::WebSocketClient() { ensureCurlInitialized(); }

WebSocketClient::~WebSocketClient() {
  // Don't call handlers from the destructor; the owner may be half destroyed.
  m_onClose = nullptr;
  m_onError = nullptr;
  cleanupHandles();
}

void WebSocketClient::cleanupHandles() {
  if (m_easy) {
    if (m_multi) {
      curl_multi_remove_handle(m_multi, m_easy);
    }
    curl_easy_cleanup(m_easy);
    m_easy = nullptr;
  }
  if (m_multi) {
    curl_multi_cleanup(m_multi);
    m_multi = nullptr;
  }
  if (m_headerList) {
    curl_slist_free_all(m_headerList);
    m_headerList = nullptr;
  }
}

bool WebSocketClient::connect(const Options& options) {
  if (m_state != State::Disconnected) {
    // Reconnecting replaces the old connection; report its end first.
    finish(static_cast< std::uint16_t >(CloseCode::Abnormal), "Replaced by a new connection");
  }
  cleanupHandles();

  m_options = options;
  m_lastError.clear();
  m_errorBuffer[0] = '\0';
  m_sendQueue.clear();
  m_pendingBytes = 0;
  m_message.clear();
  m_messageFlags = 0;
  m_inMessage = false;
  m_controlFrame.clear();
  m_discarding = false;
  m_closeSent = false;
  m_closeReceived = false;
  m_closeCode = static_cast< std::uint16_t >(CloseCode::Abnormal);
  m_closeReason.clear();

  if (!m_options.url.starts_with("ws://") && !m_options.url.starts_with("wss://")) {
    m_lastError = std::format("Not a WebSocket URL: \"{}\"", m_options.url);
    return false;
  }

  m_multi = curl_multi_init();
  m_easy = curl_easy_init();
  if (!m_multi || !m_easy) {
    m_lastError = "Couldn't create curl handles";
    cleanupHandles();
    return false;
  }

  curl_easy_setopt(m_easy, CURLOPT_URL, m_options.url.c_str());
  // 2 = connect, do the WebSocket upgrade, then hand the connection to us.
  curl_easy_setopt(m_easy, CURLOPT_CONNECT_ONLY, 2L);
  curl_easy_setopt(m_easy, CURLOPT_ERRORBUFFER, m_errorBuffer);
  curl_easy_setopt(m_easy, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(m_easy, CURLOPT_TCP_NODELAY, 1L);
  curl_easy_setopt(m_easy, CURLOPT_CONNECTTIMEOUT_MS,
                   static_cast< long >(m_options.connectTimeout.count()));
  // With CONNECT_ONLY the "transfer" is just connect + upgrade.
  curl_easy_setopt(m_easy, CURLOPT_TIMEOUT_MS,
                   static_cast< long >(m_options.connectTimeout.count()));
  if (!m_options.verifyPeer) {
    curl_easy_setopt(m_easy, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(m_easy, CURLOPT_SSL_VERIFYHOST, 0L);
  }
  if (m_options.verbose) {
    curl_easy_setopt(m_easy, CURLOPT_VERBOSE, 1L);
  }
  for (const auto& header : m_options.headers) {
    m_headerList = curl_slist_append(m_headerList, header.c_str());
  }
  if (m_headerList) {
    curl_easy_setopt(m_easy, CURLOPT_HTTPHEADER, m_headerList);
  }

  if (const CURLMcode result = curl_multi_add_handle(m_multi, m_easy); result != CURLM_OK) {
    m_lastError = std::format("curl_multi_add_handle failed: {}", curl_multi_strerror(result));
    cleanupHandles();
    return false;
  }

  m_state = State::Connecting;
  return true;
}

void WebSocketClient::poll() {
  if (m_state == State::Disconnected) {
    return;
  }
  if (m_state == State::Connecting) {
    pollConnect();
    if (m_state != State::Open) {
      return;
    }
  }
  flushSend();
  if (m_state != State::Disconnected) {
    pollReceive();
  }
  if (m_state != State::Disconnected) {
    flushSend();
  }
  if (m_state != State::Disconnected) {
    checkTimers();
  }
}

void WebSocketClient::pollConnect() {
  int running = 0;
  if (const CURLMcode result = curl_multi_perform(m_multi, &running); result != CURLM_OK) {
    fail(std::format("curl_multi_perform failed: {}", curl_multi_strerror(result)));
    return;
  }

  int remaining = 0;
  while (const CURLMsg* message = curl_multi_info_read(m_multi, &remaining)) {
    if (message->msg != CURLMSG_DONE || message->easy_handle != m_easy) {
      continue;
    }
    if (message->data.result != CURLE_OK) {
      long status = 0;
      curl_easy_getinfo(m_easy, CURLINFO_RESPONSE_CODE, &status);
      std::string text =
          m_errorBuffer[0] ? m_errorBuffer : curl_easy_strerror(message->data.result);
      if (status != 0 && status != 101) {
        text += std::format(" (HTTP {})", status);
      }
      fail(std::format("Couldn't connect to {}: {}", m_options.url, text));
      return;
    }

    // Upgraded. The easy handle stays in the multi handle, which owns the
    // connection; from here on we talk to it with curl_ws_send/recv.
    m_state = State::Open;
    m_lastReceived = m_lastPing = Clock::now();
    if (m_onOpen) {
      m_onOpen();
    }
    return;
  }
}

void WebSocketClient::pollReceive() {
  char buffer[64 * 1024];
  // Bounded so a flood of small messages can't stall the caller's frame.
  for (int i = 0; i < 4096 && m_state != State::Disconnected; ++i) {
    std::size_t received = 0;
    const curl_ws_frame* meta = nullptr;
    const CURLcode result = curl_ws_recv(m_easy, buffer, sizeof(buffer), &received, &meta);
    if (result == CURLE_AGAIN) {
      return;
    }
    if (result != CURLE_OK || !meta) {
      if (m_closeReceived) {
        finish(m_closeCode, m_closeReason); // The server hung up after the close handshake.
      } else if (m_closeSent && result == CURLE_GOT_NOTHING) {
        finish(static_cast< std::uint16_t >(CloseCode::Abnormal), {});
      } else {
        reportError(std::format("Connection lost: {}",
                                m_errorBuffer[0] ? m_errorBuffer : curl_easy_strerror(result)));
        finish(static_cast< std::uint16_t >(CloseCode::Abnormal), {});
      }
      return;
    }
    m_lastReceived = Clock::now();
    handleFrameChunk(meta->flags, std::string_view(buffer, received), meta->bytesleft == 0);
  }
}

void WebSocketClient::handleFrameChunk(const int flags, const std::string_view chunk,
                                       const bool frameDone) {
  if (flags & CURLWS_CLOSE) {
    m_controlFrame.append(chunk);
    if (frameDone) {
      const std::string payload = std::move(m_controlFrame);
      m_controlFrame.clear();
      handleClose(payload);
    }
    return;
  }
  if (flags & (CURLWS_PING | CURLWS_PONG)) {
    return; // libcurl already answered the ping
  }
  if (!(flags & (CURLWS_TEXT | CURLWS_BINARY))) {
    return;
  }

  const bool messageDone = frameDone && !(flags & CURLWS_CONT);
  if (m_closeSent || m_discarding) {
    // After our close frame, or for the rest of an oversized message: drop it.
    if (messageDone) {
      m_discarding = false;
    }
    return;
  }

  if (m_message.size() + chunk.size() > m_options.maxMessageSize) {
    reportError(std::format("Message larger than {} bytes; closing", m_options.maxMessageSize));
    m_message.clear();
    m_inMessage = false;
    m_discarding = !messageDone;
    close(CloseCode::MessageTooBig, "Message too big");
    return;
  }

  if (!m_inMessage) {
    m_messageFlags = flags & (CURLWS_TEXT | CURLWS_BINARY);
    m_inMessage = true;
  }
  m_message.append(chunk);

  if (messageDone) {
    const std::string message = std::move(m_message);
    m_message.clear();
    m_inMessage = false;
    if (m_onMessage) {
      m_onMessage(message, (m_messageFlags & CURLWS_BINARY) != 0);
    }
  }
}

void WebSocketClient::handleClose(const std::string_view payload) {
  std::uint16_t code = static_cast< std::uint16_t >(CloseCode::NoStatus);
  std::string_view reason;
  if (payload.size() >= 2) {
    code = static_cast< std::uint16_t >((static_cast< unsigned char >(payload[0]) << 8) |
                                        static_cast< unsigned char >(payload[1]));
    reason = payload.substr(2);
  }
  m_closeReceived = true;
  m_closeCode = code;
  m_closeReason = std::string(reason);

  if (!m_closeSent) {
    // Echo the status code back (RFC 6455 section 5.5.1); libcurl doesn't.
    m_closeSent = true;
    m_state = State::Closing;
    m_closeStarted = Clock::now();
    queue(CURLWS_CLOSE, closePayload(isSendableCloseCode(code)
                                         ? code
                                         : static_cast< std::uint16_t >(CloseCode::NoStatus),
                                     {}));
  }
  flushSend();
  if (m_state != State::Disconnected && m_sendQueue.empty()) {
    finish(m_closeCode, m_closeReason);
  }
}

bool WebSocketClient::queue(const unsigned flags, const std::string_view data) {
  if (m_pendingBytes + data.size() > m_options.maxPendingSendBytes) {
    reportError(std::format("Send queue over {} bytes; dropping the connection",
                            m_options.maxPendingSendBytes));
    finish(static_cast< std::uint16_t >(CloseCode::Abnormal), "Send queue overflow");
    return false;
  }
  m_sendQueue.push_back(Outgoing{flags, std::string(data)});
  m_pendingBytes += data.size();
  return true;
}

void WebSocketClient::flushSend() {
  while (!m_sendQueue.empty() && m_state != State::Disconnected) {
    Outgoing& item = m_sendQueue.front();
    std::size_t sent = 0;
    const CURLcode result = curl_ws_send(m_easy, item.data.data() + item.offset,
                                         item.data.size() - item.offset, &sent, 0, item.flags);
    if (result == CURLE_AGAIN) {
      return; // Socket full; retry the same data next poll
    }
    if (result != CURLE_OK) {
      reportError(std::format("Send failed: {}",
                              m_errorBuffer[0] ? m_errorBuffer : curl_easy_strerror(result)));
      finish(m_closeReceived ? m_closeCode : static_cast< std::uint16_t >(CloseCode::Abnormal),
             m_closeReceived ? std::string_view(m_closeReason) : std::string_view{});
      return;
    }
    item.offset += sent;
    m_pendingBytes -= sent;
    if (item.offset < item.data.size()) {
      return; // Partial write; libcurl wants the remainder of this frame next
    }
    m_sendQueue.pop_front();
  }

  if (m_sendQueue.empty() && m_closeSent && m_closeReceived && m_state != State::Disconnected) {
    finish(m_closeCode, m_closeReason);
  }
}

void WebSocketClient::checkTimers() {
  const auto now = Clock::now();
  if (m_state == State::Closing) {
    if (now - m_closeStarted > m_options.closeTimeout) {
      // The server never answered our close frame; report the code we sent.
      finish(m_closeReceived ? m_closeCode : m_ourCloseCode,
             m_closeReceived ? std::string_view(m_closeReason)
                             : std::string_view(m_ourCloseReason));
    }
    return;
  }
  if (m_state != State::Open) {
    return;
  }
  if (m_options.idleTimeout.count() > 0 && now - m_lastReceived > m_options.idleTimeout) {
    reportError("No data from the server; dropping the connection");
    finish(static_cast< std::uint16_t >(CloseCode::Abnormal), "Idle timeout");
    return;
  }
  if (m_options.pingInterval.count() > 0 && now - m_lastReceived > m_options.pingInterval &&
      now - m_lastPing > m_options.pingInterval) {
    ping();
  }
}

bool WebSocketClient::sendText(const std::string_view text) {
  if (m_state != State::Open || !queue(CURLWS_TEXT, text)) {
    return false;
  }
  flushSend();
  return m_state == State::Open;
}

bool WebSocketClient::sendBinary(const std::string_view data) {
  if (m_state != State::Open || !queue(CURLWS_BINARY, data)) {
    return false;
  }
  flushSend();
  return m_state == State::Open;
}

bool WebSocketClient::ping(const std::string_view payload) {
  if (m_state != State::Open || payload.size() > 125 || !queue(CURLWS_PING, payload)) {
    return false;
  }
  m_lastPing = Clock::now();
  flushSend();
  return m_state == State::Open;
}

void WebSocketClient::close(const CloseCode code, const std::string_view reason) {
  close(static_cast< std::uint16_t >(code), reason);
}

void WebSocketClient::close(const std::uint16_t code, const std::string_view reason) {
  if (m_state == State::Connecting) {
    finish(static_cast< std::uint16_t >(CloseCode::Abnormal),
           "Closed before the connection opened");
    return;
  }
  if (m_state != State::Open) {
    return; // Not connected, or already closing
  }
  const std::uint16_t sent =
      code == static_cast< std::uint16_t >(CloseCode::NoStatus) || isSendableCloseCode(code)
          ? code
          : static_cast< std::uint16_t >(CloseCode::Normal);
  m_ourCloseCode = sent;
  m_ourCloseReason = std::string(truncateUtf8(reason, 123));
  m_closeSent = true;
  m_state = State::Closing;
  m_closeStarted = Clock::now();
  if (queue(CURLWS_CLOSE, closePayload(sent, reason))) {
    flushSend();
  }
}

void WebSocketClient::abort() {
  if (m_state != State::Disconnected) {
    finish(static_cast< std::uint16_t >(CloseCode::Abnormal), "Aborted");
  }
}

std::size_t WebSocketClient::pendingSendBytes() const { return m_pendingBytes; }

void WebSocketClient::fail(const std::string_view message) {
  m_lastError = std::string(message);
  reportError(message);
  finish(static_cast< std::uint16_t >(CloseCode::Abnormal), message);
}

void WebSocketClient::finish(const std::uint16_t code, const std::string_view reason) {
  if (m_state == State::Disconnected) {
    return;
  }
  m_state = State::Disconnected;
  const std::string reasonCopy(reason); // `reason` may point at a member we're about to clear
  m_sendQueue.clear();
  m_pendingBytes = 0;
  m_message.clear();
  m_controlFrame.clear();
  cleanupHandles();
  if (m_onClose) {
    m_onClose(code, reasonCopy);
  }
}

void WebSocketClient::reportError(const std::string_view message) {
  m_lastError = std::string(message);
  if (m_onError) {
    m_onError(message);
  }
}

} // namespace ws
