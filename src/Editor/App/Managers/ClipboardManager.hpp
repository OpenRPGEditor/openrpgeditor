#pragma once

#include <nlohmann/json.hpp>

#include <optional>
#include <string_view>

/**
 * The system clipboard, holding what's copied the way RPG Maker MV and MZ hold it, so what's copied in one of the three
 * editors pastes in the others.
 *
 * MV and MZ put each kind of thing they copy on the clipboard as UTF-8 JSON, under a MIME type of their own:
 * application/rpgmv- or application/rpgmz- followed by the kind's name, as application/rpgmv-EventCommand. They paste
 * only when the first type on the clipboard is one of theirs, so what's copied here goes on as both, the type of the
 * editor the open project is for first.
 */
class ClipboardManager {
public:
  /** The kinds of thing MV and MZ copy and paste, each JSON as they write it */
  enum class Kind {
    EventCommand,    // An array of event commands, as in an event page's list
    MovementCommand, // An array of a movement route's steps, as in its list
    EventPage,       // An event page
    Event,           // An event on a map
    Map,             // A map and its map info, as an array of the two
    Actors,          // An array of complete database actors
  };

  static ClipboardManager& instance();

  /** Set the preferred clipboard format when a project is opened. */
  void setMZ(bool mz) noexcept {
    m_mz = mz;
  }

  /** Puts what's copied on the clipboard as a kind, in place of what was there */
  [[nodiscard]] bool set(Kind kind, const nlohmann::ordered_json& data);
  /** What the clipboard holds as a kind, copied here, in MV or in MZ; nullopt if it holds none or it isn't JSON */
  [[nodiscard]] std::optional<nlohmann::ordered_json> get(Kind kind) const;
  /** Whether the clipboard holds a kind, for whether pasting it can be offered; cheap enough to ask every frame */
  [[nodiscard]] bool has(Kind kind) const;
  /** Puts text on the clipboard, in place of what was there */
  void setText(std::string_view text);

private:
  ClipboardManager() = default;
  bool m_mz = false;
};
