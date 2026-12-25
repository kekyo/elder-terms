// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"
#ifdef __WXGTK__
#include "../../elder-terms-terminal/src/wx/terminal-host.h"
#include <elder-terms/settings.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <wx/utils.h>
#include <stdexcept>
#include <wx/app.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/textctrl.h>

static wxWindow *find_named(wxWindow *parent, const wxString &name) {
  if (parent->GetName() == name) return parent;
  for (auto *child : parent->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

static wxChoice *find_connection_kind(wxWindow *parent) {
  if (auto *choice = dynamic_cast<wxChoice *>(parent)) return choice;
  for (auto *child : parent->GetChildren())
    if (auto *found = find_connection_kind(child)) return found;
  return nullptr;
}

class SerialSelectorTest final : public wxApp {
public:
  bool OnInit() override {
    try {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("elder-terms-serial-selector-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
#ifdef __WXGTK__
    const auto dev = root / "dev";
    const auto stable = root / "by-id";
    const auto ports = root / "by-path";
    const auto sys = root / "sys";
    for (const auto &folder : {dev, stable, ports, sys / "ttyUSB7/device"})
      std::filesystem::create_directories(folder);
    std::ofstream(dev / "ttyUSB7") << "";
    std::ofstream(sys / "ttyUSB7/device/serial") << "TEST12345678";
    std::ofstream(sys / "ttyUSB7/device/product") << "Serial Adapter";
    std::filesystem::create_symlink(dev / "ttyUSB7", stable / "adapter");
    std::filesystem::create_symlink(dev / "ttyUSB7", ports / "port-7");
    setenv("ELDER_TERMS_SERIAL_DEV_ROOT", dev.c_str(), 1);
    setenv("ELDER_TERMS_SERIAL_BY_ID_ROOT", stable.c_str(), 1);
    setenv("ELDER_TERMS_SERIAL_BY_PATH_ROOT", ports.c_str(), 1);
    setenv("ELDER_TERMS_SERIAL_SYS_CLASS_TTY_ROOT", sys.c_str(), 1);
    std::shared_ptr<const elder_terms::SettingsStore> opened;
#endif
    auto *launcher = elder_terms::create_local_launcher(root,
        [](const elder_terms::SettingsStore &) { return true; },
#ifdef __WXGTK__
        [&opened](const elder_terms::RemoteConnectionProfile &profile) {
          opened = profile.draft;
          return true;
        });
#else
        [](const elder_terms::RemoteConnectionProfile &) { return true; });
#endif
    auto *kind = find_connection_kind(launcher);
    if (!kind) throw std::runtime_error("connection kind selector is missing");
    if (!kind->SetStringSelection("Serial")) std::exit(1);
    wxCommandEvent selected(wxEVT_CHOICE, kind->GetId());
    selected.SetEventObject(kind);
    kind->GetEventHandler()->ProcessEvent(selected);
    auto *device = dynamic_cast<wxTextCtrl *>(find_named(launcher, "serial-device"));
    if (!device) throw std::runtime_error("editable serial device is missing");
#ifdef _WIN32
    auto *ports = dynamic_cast<wxChoice *>(find_named(launcher, "serial-port-choice"));
    if (!ports) throw std::runtime_error("detected COM port selector is missing");
    const auto *expected = std::getenv("ELDER_TERMS_TEST_COM_PORT");
    if (expected) {
      const auto index = ports->FindString(expected);
      if (index == wxNOT_FOUND) throw std::runtime_error("connected COM port is missing");
      ports->SetSelection(index);
      wxCommandEvent changed(wxEVT_CHOICE, ports->GetId());
      changed.SetEventObject(ports);
      ports->GetEventHandler()->ProcessEvent(changed);
      if (device->GetValue() != expected)
        throw std::runtime_error("selected COM port was not copied to manual field");
    }
#else
    if (find_named(launcher, "serial-port-choice"))
      throw std::runtime_error("Windows COM selector must not appear on Linux");
#ifdef __WXGTK__
    auto *choices = dynamic_cast<wxChoice *>(find_named(launcher, "serial-device-choice"));
    auto *mode = dynamic_cast<wxTextCtrl *>(find_named(launcher, "setting-serial-device_match_mode"));
    auto *usb = dynamic_cast<wxTextCtrl *>(find_named(launcher, "setting-serial-device_usb_serial"));
    if (!choices || !mode || !usb) throw std::runtime_error("Linux serial identity selector missing");
    mode->SetValue("by-id");
    if (choices->GetCount() != 1 || !choices->GetString(0).Contains("Serial Adapter"))
      throw std::runtime_error("USB identity not listed");
    choices->SetSelection(0);
    wxCommandEvent changed(wxEVT_CHOICE, choices->GetId());
    changed.SetEventObject(choices);
    choices->GetEventHandler()->ProcessEvent(changed);
    if (device->GetValue() != (stable / "adapter").string() || usb->GetValue() != "TEST12345678")
      throw std::runtime_error("USB target and serial not copied");
    const auto launch = [&] {
      opened.reset();
      wxCommandEvent event(wxEVT_MENU, wxID_OPEN);
      launcher->GetEventHandler()->ProcessEvent(event);
      if (!opened) throw std::runtime_error("Cannot try the edited serial connection");
      return elder_terms::serial_connection_settings(*opened);
    };
    if (launch().device_usb_serial != "TEST12345678")
      throw std::runtime_error("The selected USB identity must reach the connection");
    device->SetValue((stable / "absent").string());
    if (choices->GetSelection() != wxNOT_FOUND || usb->GetValue() == "TEST12345678")
      throw std::runtime_error("Typing another path must not keep the previous USB identity");
    if (launch().device_usb_serial)
      throw std::runtime_error("A manual target inherited an unrelated USB identity");
    device->SetValue((stable / "adapter").string());
    if (usb->IsEditable() || usb->GetValue() != "TEST12345678")
      throw std::runtime_error("The connected device supplies the read-only USB identity");
    mode->SetValue("by-path");
    if (device->GetValue() != (ports / "port-7").string())
      throw std::runtime_error("USB identity not mapped to physical port");
    std::filesystem::remove(ports / "port-7");
    const auto wait_count = [&](unsigned count) {
      for (int i = 0; i < 100 && choices->GetCount() != count; ++i) {
        wxYield();
        wxMilliSleep(20);
      }
      return choices->GetCount() == count;
    };
    if (!wait_count(0) || device->GetValue() != (ports / "port-7").string())
      throw std::runtime_error("Unplug must refresh choices but preserve the saved port");
    if (!wxWindow::FindWindowByLabel(wxString::FromUTF8((stable / "adapter").string()), launcher) ||
        !wxWindow::FindWindowByLabel(wxString::FromUTF8((dev / "ttyUSB7").string()), launcher))
      throw std::runtime_error("A known USB adapter lost its stable ID and node when the port disappeared");
    if (launch().device != (ports / "port-7").string())
      throw std::runtime_error("Observed metadata must not redirect a connection to another port");
    std::filesystem::create_symlink(dev / "ttyUSB7", ports / "port-7");
    if (!wait_count(1) || choices->GetSelection() != 0)
      throw std::runtime_error("Replug must restore the selected device");
#endif
#endif
    device->SetValue("COM99");
    if (device->GetValue() != "COM99")
      throw std::runtime_error("manual serial device entry must remain editable");
#ifdef _WIN32
    if (ports->GetSelection() != wxNOT_FOUND)
      throw std::runtime_error("manual entry must clear the old detected-port selection");
#endif
    launcher->Destroy();
    std::filesystem::remove_all(root);
    std::exit(0);
    } catch (const std::exception &error) {
      std::fprintf(stderr, "%s\n", error.what());
      std::exit(1);
    }
  }
};

wxIMPLEMENT_APP(SerialSelectorTest);
