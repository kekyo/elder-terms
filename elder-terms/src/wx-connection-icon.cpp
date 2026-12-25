// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-connection-icon.h"
#include "wx-setting-controls.h"
#include <elder-terms/connection-icon-presets.h>
#include <elder-terms/connection-icon.h>
#include <algorithm>
#include <array>
#include <unordered_map>
#include <wx/button.h>
#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/filedlg.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/settings.h>
#include <wx/textctrl.h>
#include <wx/vscroll.h>

namespace elder_terms {

wxBitmap wx_connection_thumbnail(const std::string &specification, int pixels) {
  if (const auto image = connection_icon_preset_thumbnail(specification, pixels))
    return wxBitmap(GDK_PIXBUF(g_object_ref(image.get())));
  if (const auto image = default_connection_icon())
    return wxBitmap(wxBitmap(GDK_PIXBUF(g_object_ref(image.get()))).ConvertToImage().Scale(pixels, pixels, wxIMAGE_QUALITY_HIGH));
  return {};
}

struct IconChoice {
  const ConnectionIconPreset *preset;
  std::string specification;
};

struct IconRow {
  wxString heading;
  std::vector<IconChoice> entries;
};

static bool matches(const std::string &value, const wxString &query) {
  return query.empty() || wxString::FromUTF8(value).Lower().Contains(query);
}

// Draw only the visible rows. A full catalog contains thousands of icons.
class IconGrid final : public wxVScrolledWindow {
  static constexpr int columns = 8;
  std::vector<IconRow> rows;
  std::unordered_map<std::string, wxBitmap> cache;
  int row = -1;
  int column = 0;
  const int pixels;
  wxDialog &dialog;

  wxCoord OnGetRowHeight(std::size_t index) const override {
    return FromDIP(rows[index].entries.empty() ? 32 : 52);
  }

  int cell_width() const { return std::max(1, GetClientSize().x / columns); }

  const IconChoice *hit(const wxPoint &point) const {
    const auto index = VirtualHitTest(point.y);
    if (index < 0 || index >= static_cast<int>(rows.size()) || point.x < 0) return nullptr;
    const auto &entries = rows[index].entries;
    const auto x = static_cast<std::size_t>(point.x / cell_width());
    return x < entries.size() ? &entries[x] : nullptr;
  }

  void paint() {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(GetBackgroundColour()));
    dc.Clear();
    dc.SetTextForeground(GetForegroundColour());
    dc.SetPen(*wxTRANSPARENT_PEN);
    int y = 0;
    for (auto i = GetVisibleRowsBegin(); i < GetVisibleRowsEnd() && i < rows.size(); ++i) {
      const auto &current = rows[i];
      const int height = OnGetRowHeight(i);
      if (current.entries.empty()) dc.DrawText(current.heading, FromDIP(5), y + FromDIP(6));
      for (std::size_t j = 0; j < current.entries.size(); ++j) {
        const auto &entry = current.entries[j];
        const auto x = static_cast<int>(j) * cell_width();
        if (static_cast<int>(i) == row && static_cast<int>(j) == column) {
          dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT)));
          dc.DrawRoundedRectangle(x + 1, y + 1, cell_width() - 2, height - 2, FromDIP(4));
        }
        if (cache.size() >= 256) cache.clear();
        auto &bitmap = cache[entry.specification];
        if (!bitmap.IsOk()) bitmap = wx_connection_thumbnail(entry.specification, pixels);
        if (bitmap.IsOk()) dc.DrawBitmap(bitmap, x + (cell_width() - pixels) / 2,
                                          y + (height - pixels) / 2, true);
      }
      y += height;
    }
  }

  void move(int dx, int dy) {
    if (row < 0) return;
    int next = row;
    int x = column + dx;
    if (x < 0) { dy = -1; x = columns - 1; }
    if (x >= static_cast<int>(rows[row].entries.size())) { dy = 1; x = 0; }
    if (dy) {
      do {
        next += dy;
        if (next < 0 || next >= static_cast<int>(rows.size())) return;
      } while (rows[next].entries.empty());
    }
    row = next;
    column = std::min(x, static_cast<int>(rows[row].entries.size()) - 1);
    if (!IsRowVisible(row) || static_cast<std::size_t>(row + 1) == GetVisibleRowsEnd())
      ScrollToRow(std::max(0, row - 1));
    Refresh();
  }

public:
  std::string selected;

  explicit IconGrid(wxDialog &owner)
      : wxVScrolledWindow(&owner, wxID_ANY, wxDefaultPosition, owner.FromDIP(wxSize(476, 345)),
                          wxWANTS_CHARS | wxBORDER_SIMPLE),
        pixels(FromDIP(40)), dialog(owner) {
    SetMinSize(FromDIP(wxSize(446, 210)));
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_PAINT, [this](wxPaintEvent &) { paint(); });
    Bind(wxEVT_MOTION, [this](wxMouseEvent &event) {
      const auto *item = hit(event.GetPosition());
      const auto label = item ? wxString::FromUTF8(item->preset->name) : wxString();
      if (label != GetToolTipText()) SetToolTip(label);
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &event) {
      if (const auto *item = hit(event.GetPosition())) {
        selected = item->specification;
        dialog.EndModal(wxID_OK);
      }
    });
    owner.Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &event) {
      const auto key = event.GetKeyCode();
      if (key == WXK_ESCAPE) dialog.EndModal(wxID_CANCEL);
      else if (key == WXK_DOWN || key == WXK_UP) {
        if (!HasFocus()) SetFocus();
        else move(0, key == WXK_DOWN ? 1 : -1);
      } else if (HasFocus() && (key == WXK_LEFT || key == WXK_RIGHT))
        move(key == WXK_RIGHT ? 1 : -1, 0);
      else if (HasFocus() && (key == WXK_RETURN || key == WXK_NUMPAD_ENTER)) accept();
      else event.Skip();
    });
  }

  void accept() {
    if (row < 0) return;
    selected = rows[row].entries[column].specification;
    dialog.EndModal(wxID_OK);
  }

  void filter(wxString query) {
    query = query.Lower().Trim().Trim(false);
    std::vector<IconRow> filtered;
    struct Group { ConnectionIconFamily family; const char *label; bool white; };
    constexpr Group groups[] = {
        {ConnectionIconFamily::Noto, "Emoji", false},
        {ConnectionIconFamily::Material, "Material (Black)", false},
        {ConnectionIconFamily::Material, "Material (White)", true},
        {ConnectionIconFamily::GlyphsPoly, "Glyphs Poly", false}};
    for (const auto &group : groups) {
      bool started = false;
      for (const auto &icon : connection_icon_presets()) {
        if (icon.family != group.family) continue;
        auto id = group.white ? "material:white:" + icon.specification.substr(9) : icon.specification;
        if (!matches(icon.name, query) && !matches(id, query)) continue;
        if (!started) {
          filtered.push_back({wx_ui_text(group.label), {}});
          started = true;
        }
        if (filtered.back().entries.empty() || filtered.back().entries.size() == columns)
          filtered.emplace_back();
        filtered.back().entries.push_back({&icon, std::move(id)});
      }
    }
    row = filtered.empty() ? -1 : 1;
    column = 0;
    if (filtered.empty()) filtered.push_back({wx_ui_text("No matching icons"), {}});
    SetRowCount(0);
    rows.swap(filtered);
    SetRowCount(rows.size());
    ScrollToRow(0);
    Refresh();
  }
};

void choose_connection_icon(wxTextCtrl &editor) {
  wxDialog dialog(&editor, wxID_ANY, wx_ui_text("Choose icon"), wxDefaultPosition,
                  wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  auto *column = new wxBoxSizer(wxVERTICAL);
  const int gap = dialog.FromDIP(8);
  auto *search = new wxSearchCtrl(&dialog, wxID_ANY);
  search->SetDescriptiveText(wx_ui_text("Search icons…"));
  auto *grid = new IconGrid(dialog);
  search->Bind(wxEVT_TEXT, [grid, search](wxCommandEvent &) { grid->filter(search->GetValue()); });
  search->Bind(wxEVT_SEARCH, [grid](wxCommandEvent &) { grid->accept(); });
  grid->filter({});
  auto *file = new wxButton(&dialog, wxID_ANY, wx_ui_text("Choose image file…"));
  file->Bind(wxEVT_BUTTON, [&editor, grid, &dialog](wxCommandEvent &) {
    wxFileDialog picker(&dialog, wx_ui_text("Choose image file…"), "", "",
                        "PNG, JPEG|*.png;*.jpg;*.jpeg;*.PNG;*.JPG;*.JPEG",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (editor.GetValue().StartsWith("file:")) picker.SetPath(editor.GetValue().Mid(5));
    if (picker.ShowModal() == wxID_OK) {
      grid->selected = "file:" + picker.GetPath().utf8_string();
      dialog.EndModal(wxID_OK);
    }
  });
  column->Add(search, 0, wxEXPAND | wxALL, gap);
  column->Add(grid, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);
  auto *buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(file);
  buttons->AddStretchSpacer();
  buttons->Add(new wxButton(&dialog, wxID_CANCEL, wx_ui_text("Cancel")));
  column->Add(buttons, 0, wxEXPAND | wxALL, gap);
  dialog.SetSizerAndFit(column);
  dialog.SetSize(dialog.FromDIP(wxSize(496, 490)));
  search->SetFocus();
  if (dialog.ShowModal() == wxID_OK && !grid->selected.empty())
    editor.SetValue(wxString::FromUTF8(grid->selected));
}

} // namespace elder_terms
