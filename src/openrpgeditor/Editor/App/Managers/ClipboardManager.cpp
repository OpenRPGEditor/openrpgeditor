#include "Editor/App/Managers/ClipboardManager.hpp"

#include "Database/Database.hpp"

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <array>
#include <cstring>
#include <string>

namespace {
// MV's and MZ's names for each kind, after their prefix
std::string_view kindName(const ClipboardManager::Kind kind) {
  switch (kind) {
  case ClipboardManager::Kind::EventCommand:
    return "EventCommand";
  case ClipboardManager::Kind::MovementCommand:
    return "MovementCommand";
  case ClipboardManager::Kind::EventPage:
    return "EventPage";
  case ClipboardManager::Kind::Event:
    return "event";
  case ClipboardManager::Kind::Map:
    return "map";
  }
  return {};
}

// The kind's MIME types, the one of the editor the open project is for first, as MV and MZ look only at the first
std::array<std::string, 2> mimeTypes(const ClipboardManager::Kind kind) {
  const std::string mv = std::string("application/rpgmv-").append(kindName(kind));
  const std::string mz = std::string("application/rpgmz-").append(kindName(kind));
  if (const Database* database = Database::instance(); database && database->isMZ()) {
    return {mz, mv};
  }
  return {mv, mz};
}

std::optional<nlohmann::ordered_json> parse(std::string text) {
  // Memory on the Windows clipboard can run past the data, with zeros
  while (!text.empty() && text.back() == '\0') {
    text.pop_back();
  }
  auto json = nlohmann::ordered_json::parse(text, nullptr, false);
  if (json.is_discarded()) {
    return std::nullopt;
  }
  return json;
}

#ifdef _WIN32
// SDL puts only text and images on the Windows clipboard, keeping other types to itself, so these go on it here
UINT clipboardFormat(const std::string& mimeType) { return RegisterClipboardFormatA(mimeType.c_str()); }

// What's put on the clipboard needs a window to own it
HWND clipboardOwner() {
  SDL_Window* window = SDL_GetKeyboardFocus();
  if (!window) {
    int count = 0;
    if (SDL_Window** windows = SDL_GetWindows(&count)) {
      window = count > 0 ? windows[0] : nullptr;
      SDL_free(windows);
    }
  }
  if (!window) {
    return nullptr;
  }
  return static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}
#else
// What's on the clipboard, given to SDL, which asks for it when something pastes it
struct Offer {
  std::string data;
  std::array<std::string, 2> types;
  std::array<const char*, 2> typeNames{};
};

const void* SDLCALL provide(void* userdata, const char*, size_t* size) {
  const auto* offer = static_cast<const Offer*>(userdata);
  *size = offer->data.size();
  return offer->data.data();
}

void SDLCALL release(void* userdata) { delete static_cast<Offer*>(userdata); }
#endif
} // namespace

ClipboardManager& ClipboardManager::instance() {
  static ClipboardManager instance;
  return instance;
}

void ClipboardManager::set(const Kind kind, const nlohmann::ordered_json& data) {
  const std::string text = data.dump();
#ifdef _WIN32
  if (!OpenClipboard(clipboardOwner())) {
    return;
  }
  EmptyClipboard();
  for (const auto& type : mimeTypes(kind)) {
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, text.size());
    if (!memory) {
      continue;
    }
    if (void* bytes = GlobalLock(memory)) {
      std::memcpy(bytes, text.data(), text.size());
      GlobalUnlock(memory);
      if (SetClipboardData(clipboardFormat(type), memory)) {
        continue;
      }
    }
    GlobalFree(memory);
  }
  CloseClipboard();
#else
  auto* offer = new Offer{text, mimeTypes(kind)};
  for (size_t i = 0; i < offer->types.size(); ++i) {
    offer->typeNames[i] = offer->types[i].c_str();
  }
  // SDL lets go of the offer, calling release, when something else is put on the clipboard, or here if it can't take it
  SDL_SetClipboardData(provide, release, offer, offer->typeNames.data(), offer->typeNames.size());
#endif
}

std::optional<nlohmann::ordered_json> ClipboardManager::get(const Kind kind) const {
#ifdef _WIN32
  if (!OpenClipboard(clipboardOwner())) {
    return std::nullopt;
  }
  std::optional<nlohmann::ordered_json> json;
  for (const auto& type : mimeTypes(kind)) {
    HANDLE memory = GetClipboardData(clipboardFormat(type));
    if (!memory) {
      continue;
    }
    if (const auto* bytes = static_cast<const char*>(GlobalLock(memory))) {
      json = parse(std::string(bytes, GlobalSize(memory)));
      GlobalUnlock(memory);
    }
    if (json) {
      break;
    }
  }
  CloseClipboard();
  return json;
#else
  for (const auto& type : mimeTypes(kind)) {
    if (!SDL_HasClipboardData(type.c_str())) {
      continue;
    }
    size_t size = 0;
    void* bytes = SDL_GetClipboardData(type.c_str(), &size);
    if (!bytes) {
      continue;
    }
    auto json = parse(std::string(static_cast<const char*>(bytes), size));
    SDL_free(bytes);
    if (json) {
      return json;
    }
  }
  return std::nullopt;
#endif
}

bool ClipboardManager::has(const Kind kind) const {
#ifdef _WIN32
  for (const auto& type : mimeTypes(kind)) {
    if (IsClipboardFormatAvailable(clipboardFormat(type))) {
      return true;
    }
  }
  return false;
#else
  // The types SDL keeps track of as the clipboard changes, where asking whether it has one can fetch the data
  size_t count = 0;
  char** types = SDL_GetClipboardMimeTypes(&count);
  if (!types) {
    return false;
  }
  bool found = false;
  for (const auto& type : mimeTypes(kind)) {
    for (size_t i = 0; i < count && !found; ++i) {
      found = type == types[i];
    }
  }
  SDL_free(types);
  return found;
#endif
}

void ClipboardManager::setText(const std::string_view text) { SDL_SetClipboardText(std::string(text).c_str()); }
