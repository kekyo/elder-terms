// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "connection-catalog.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <wx/string.h>
#include <wx/vlbox.h>

class wxFrame;
class wxStaticBitmap;

namespace elder_terms {

struct TerminalDispatcher;

/** A single-selection connection list with per-profile icons. */
class WxConnectionRows final : public wxVListBox {
  struct Row;
  std::shared_ptr<TerminalDispatcher> dispatcher;
  std::vector<std::shared_ptr<Row>> rows;
  void OnDrawItem(wxDC &dc, const wxRect &rect, size_t index) const override;
  wxCoord OnMeasureItem(size_t index) const override;
public:
  /** Creates the connection list in the launcher splitter. */
  explicit WxConnectionRows(wxWindow *parent);
  /** @returns Number of saved rows plus the optional draft. */
  size_t GetCount() const { return rows.size(); }
  /** @returns The selected name or an empty string. */
  wxString GetStringSelection() const;
  /** @returns The index of a matching name, or wxNOT_FOUND. */
  int FindString(const wxString &label, bool case_sensitive) const;
  /** @returns The row at a client coordinate, or wxNOT_FOUND. */
  int HitTest(const wxPoint &point) const;
  /** Clears the rows and cancels pending icon loads. */
  void Clear();
  /** Appends a connection with its display name. */
  void Append(const wxString &name);
  /** Removes a draft at the supplied index. */
  void Delete(size_t index);
  /** Changes the name shown for a draft. */
  void SetString(size_t index, const wxString &name);
  /** Loads a saved icon or current draft into the list and optional preview. */
  void set_icon(size_t index, const std::string &specification, wxStaticBitmap *preview);
};

/** Returns the first available numbered copy name for a profile. */
std::string next_connection_copy_name(
    const std::string &source_name,
    const std::vector<ConnectionProfile> &profiles);

/** Operations owned by the launcher editor and used by the connection list. */
struct WxConnectionListCallbacks {
  /** Returns the profiles in the same order as the list box rows. */
  std::function<std::vector<ConnectionProfile>()> profiles;
  /** Returns the profile currently loaded in the editor, if any. */
  std::function<std::optional<std::filesystem::path>()> current_path;
  /** Returns true while the editor contains unsaved changes. */
  std::function<bool()> is_dirty;
  /** Asks whether pending editor changes may be discarded. */
  std::function<bool()> confirm_discard;
  /** Loads the selected profile and refreshes the list, or starts a new draft. */
  std::function<void(const std::optional<std::filesystem::path> &)> select_profile;
  /** Rebuilds the rows without replacing the current editor draft. */
  std::function<void()> refresh_list_preserving_editor;
  /** Tracks a disk rename while retaining unsaved editor fields. */
  std::function<void(const std::filesystem::path &)> track_external_rename;
  /** Saves the current editor draft and returns whether it was saved. */
  std::function<bool()> save_profile;
  /** Saves a copy of the selected editor draft under the supplied unique name. */
  std::function<ConnectionSaveResult(const std::string &)> duplicate_profile;
  /** Updates the application default when its named connection is changed. */
  std::function<void(const std::string &, const std::string &)> replace_default_reference;
  /** Focuses the connection name field after beginning a new draft. */
  std::function<void()> focus_name;
  /** Displays a user-visible failure. */
  std::function<void(const wxString &)> show_error;
};

/** List actions and external-file change handling for a wx launcher. */
class WxConnectionList final {
public:
  /** Attaches context menu, F2, and directory monitoring to the list. */
  WxConnectionList(wxFrame &owner, WxConnectionRows &list,
                   const std::filesystem::path &directory,
                   WxConnectionListCallbacks callbacks);
  ~WxConnectionList();
  WxConnectionList(const WxConnectionList &) = delete;
  WxConnectionList &operator=(const WxConnectionList &) = delete;

  /** Captures the selected profile's current disk contents after a load/save. */
  void observe_selection();

  /**
   * Checks for an external edit before overwriting the selected profile.
   * @returns True when saving may continue, including confirmed overwrite.
   */
  bool before_save();

private:
  struct State;
  std::shared_ptr<State> state;
};

} // namespace elder_terms
