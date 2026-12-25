// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/file-transfer/wx-transfer-queue.h"
#include "../../../elder-terms-terminal/src/wx/terminal-caption.h"
#include "../../../elder-terms-terminal/src/wx/terminal-dispatcher.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/sizer.h>

using namespace elder_terms;

namespace elder_terms {
void request_terminal_menu(wxFrame &, TerminalMenu) {}
}

class QueueClient final : public RemoteFileClient {
public:
  RemoteFileCapabilities capabilities() const noexcept override { return {}; }
  cardio::promise<RemoteDirectorySnapshot> load_directory_async(std::string, cardio::cancellation) override {
    throw std::logic_error("No directory request expected");
    co_return {};
  }
  cardio::promise<std::optional<RemoteFileAttributes>> lstat_async(std::string, cardio::cancellation) override {
    throw std::logic_error("No stat request expected");
    co_return std::nullopt;
  }
  cardio::promise<std::string> read_link_async(std::string, cardio::cancellation) override {
    throw std::logic_error("No link request expected");
    co_return {};
  }
  cardio::promise<void> make_directory_async(std::string, std::optional<std::uint32_t>,
                                               cardio::cancellation) override { co_return; }
  cardio::promise<void> remove_file_async(std::string, cardio::cancellation) override { co_return; }
  cardio::promise<void> remove_directory_async(std::string, cardio::cancellation) override { co_return; }
  cardio::promise<void> rename_async(std::string, std::string, cardio::cancellation) override { co_return; }
  cardio::promise<void> make_symbolic_link_async(std::string, std::string,
                                                  cardio::cancellation) override { co_return; }
  cardio::promise<void> set_attributes_async(std::string, RemoteFileAttributes,
                                              cardio::cancellation) override { co_return; }
  cardio::promise<std::unique_ptr<RemoteFileReader>> open_read_async(std::string,
                                                                      cardio::cancellation) override {
    throw std::logic_error("No read request expected");
    co_return nullptr;
  }
  cardio::promise<std::unique_ptr<RemoteFileWriter>> open_write_async(std::string, std::uint64_t,
      std::optional<std::uint32_t>, cardio::cancellation) override {
    throw std::logic_error("No write request expected");
    co_return nullptr;
  }
  bool try_begin_transfer() override { return true; }
  void end_transfer() override {}
};

static wxWindow *find_named(wxWindow *root, const wxString &name) {
  if (root->GetName() == name) return root;
  for (auto *child : root->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

static wxButton *find_button(wxWindow *root, const wxString &label) {
  if (auto *button = dynamic_cast<wxButton *>(root); button && button->GetLabel() == label) return button;
  for (auto *child : root->GetChildren())
    if (auto *found = find_button(child, label)) return found;
  return nullptr;
}

static void require(bool ok, const char *message) {
  if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static void click(wxButton &button) {
  wxCommandEvent event(wxEVT_BUTTON, button.GetId());
  button.GetEventHandler()->ProcessEvent(event);
}

class QueueTest final : public wxApp {
  std::shared_ptr<TerminalDispatcher> dispatcher;
  std::unique_ptr<WxTransferQueue> queue;
  wxFrame *frame = nullptr;

public:
  bool OnInit() override {
    dispatcher = terminal_dispatcher();
    frame = new wxFrame(nullptr, wxID_ANY, "Queue test");
    queue = std::make_unique<WxTransferQueue>(*frame);
    queue->attach(std::make_shared<QueueClient>(), "FTP");
    auto *layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(queue->create_history(frame), 1, wxEXPAND);
    frame->SetSizer(layout);
    frame->SetClientSize(450, 230);
    frame->Show();
    CallAfter([this] {
      auto *rows = dynamic_cast<wxListCtrl *>(find_named(frame, "transfer-history-jobs"));
      auto *cancel = dynamic_cast<wxButton *>(find_named(frame, "transfer-history-cancel"));
      auto *clear = find_button(frame, "Clear finished");
      require(rows && cancel && clear, "Transfer history controls are missing");
      FileTransferRequest first;
      first.direction = FileTransferDirection::send;
      first.source_paths = {"/local/first"};
      first.destination_directory = "/remote";
      FileTransferRequest second = first;
      second.source_paths = {"/local/second"};
      queue->add(first);
      queue->add(second);
      require(rows->GetItemCount() == 2 && rows->GetItemText(0, 1) == "Queued" &&
          rows->GetItemText(1, 1) == "Queued", "Multiple jobs were not queued");
      rows->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
      click(*cancel);
      require(rows->GetItemText(0, 1) == "Canceled" && rows->GetItemText(1, 1) == "Queued",
          "Cancel did not target the selected job");
      click(*clear);
      require(rows->GetItemCount() == 1 && rows->GetItemText(0, 2) == "/local/second" &&
          rows->GetItemText(0, 1) == "Queued", "Clear finished removed a pending job");
      for (int index = 0; index < 35; ++index) {
        FileTransferRequest next = first;
        next.source_paths = {"/local/item-" + std::to_string(index)};
        queue->add(next);
      }
      queue->show();
      const auto selected = rows->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
      const auto top = rows->GetTopItem();
      const auto count = rows->GetCountPerPage();
      require(count > 0 && selected == rows->GetItemCount() - 1 &&
          selected >= top && selected < top + count,
          "The selected history job is outside the visible area");
      std::exit(0);
    });
    return true;
  }
};

wxIMPLEMENT_APP(QueueTest);
