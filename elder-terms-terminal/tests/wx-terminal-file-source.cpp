// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <wx/app.h>
#include <wx/dataobj.h>
#include <wx/dnd.h>
#include <wx/frame.h>
#include <wx/panel.h>

// A separate desktop application offering files through the native drag protocol.
class FileSource final : public wxApp {
public:
  bool OnInit() override {
    if (argc < 2) return false;
    auto *frame = new wxFrame(nullptr, wxID_ANY, "Drag a text file", wxDefaultPosition, wxSize(220, 180));
    auto *area = new wxPanel(frame);
    area->Bind(wxEVT_MOTION, [this, area](wxMouseEvent &event) {
      if (!event.Dragging() || !event.LeftIsDown()) return;
      wxFileDataObject file;
      for (int index = 1; index < argc; ++index) file.AddFile(argv[index]);
      wxDropSource source(file, area);
      source.DoDragDrop(wxDrag_CopyOnly);
    });
    frame->Show();
    return true;
  }
};

wxIMPLEMENT_APP(FileSource);
