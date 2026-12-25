// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <cardio.h>
#include <functional>
#include <wx/bitmap.h>
#include <string>

class wxTextCtrl;

namespace elder_terms {

/** @param editor Entry containing the saved icon specification. */
void choose_connection_icon(wxTextCtrl &editor);

/**
 * Supplies a bitmap for a preset, using the application icon for an unknown ID.
 * @param specification Saved identifier.
 * @param pixels Requested square edge length.
 * @returns The decoded bitmap.
 */
wxBitmap wx_connection_thumbnail(const std::string &specification, int pixels);

/**
 * Loads a file-backed icon without blocking the event loop.
 * @param specification Stored file reference.
 * @param cancellation Cancels delivery after the row changes or disappears.
 * @param publish Receives the bitmap and an optional diagnostic on the UI thread.
 * @returns Completion of the load and notification.
 */
cardio::promise<void> load_wx_connection_image(std::string specification,
    cardio::cancellation cancellation,
    std::function<void(const wxBitmap &, const wxString &)> publish);

} // namespace elder_terms
