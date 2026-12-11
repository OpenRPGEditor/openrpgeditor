#pragma once

#include "Editor/CommonUI/ModalDialog.hpp"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

/**
 * The list down the side of a database tab, like the MV editor's DataListBox: a group box titled with what's listed,
 * the records by id and name, and a button to change how many there are.
 *
 * Every record tab draws its list with this, so they all look and behave the same.
 */
class RecordListBox {
public:
  struct Result {
    // The record that was picked this frame
    std::optional<int> selected;
    // The new number of records, when Change Maximum was confirmed this frame
    std::optional<int> maximum;
  };

  /**
   * @p title names what's listed, like "Actors". @p maximumLimit is the most records Change Maximum allows.
   */
  RecordListBox(std::string title, std::string id, int maximumLimit = 9999);

  /**
   * Draws the records in @p ids, @p count being how many there are in all. @p label names a record and @p isHeader
   * tells which records are category headers, which are shown inverted. Fills the space it's given.
   */
  Result draw(std::span<const int> ids, int count, int selectedId, const std::function<std::string(int)>& label, const std::function<bool(int)>& isHeader = {});

  /**
   * Every id from 1 to @p count, for lists that aren't filtered.
   */
  static std::vector<int> allIds(int count);

  /**
   * Scrolls the list back to the top on the next frame, for when its filter changed.
   */
  void scrollToTop() { m_scrollToTop = true; }

private:
  std::optional<int> drawChangeMaximumDialog();

  std::string m_title;
  std::string m_id;
  int m_maximumLimit;
  ModalDialog m_maximumDialog;
  bool m_maximumDialogOpen{false};
  int m_maximum{0};
  bool m_scrollToTop{false};
};
