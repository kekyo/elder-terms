// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-launcher-rules.h"

#include <elder-terms/settings.h>
#include <elder-terms/localization.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

static wxWindow *find_named(wxWindow *root, const wxString &name) {
  if (root->GetName() == name) return root;
  for (auto *child : root->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

static bool has_label(wxWindow *root, const wxString &text) {
  if (auto *label = dynamic_cast<wxStaticText *>(root);
      label && label->GetLabel() == text) return true;
  for (auto *child : root->GetChildren())
    if (has_label(child, text)) return true;
  return false;
}

static void click(wxButton *button) {
  wxCommandEvent event(wxEVT_BUTTON, button->GetId());
  event.SetEventObject(button);
  button->GetEventHandler()->ProcessEvent(event);
}

static void require(bool accepted, const char *message) {
  if (!accepted) {
    std::fprintf(stderr, "%s\n", message);
    std::exit(1);
  }
}

class RulesTest final : public wxApp {
public:
  bool OnInit() override {
    auto *frame = new wxFrame(nullptr, wxID_ANY, "Rule editor test");
    elder_terms::SettingsStore store;
    store.macro_rules = {
        {"rule1", "one", elder_terms::MacroSendAction{"first"}},
        {"rule3", "three", elder_terms::MacroSendAction{"third"}},
    };
    elder_terms::WxLauncherRules macros(frame, true, []() {});
    macros.load(store);
    auto *list = dynamic_cast<wxListBox *>(find_named(&macros, "macro-rule-list"));
    auto *add = dynamic_cast<wxButton *>(find_named(&macros, "macro-add-rule"));
    auto *remove = dynamic_cast<wxButton *>(find_named(&macros, "macro-remove-rule"));
    auto *regex = dynamic_cast<wxTextCtrl *>(find_named(&macros, "macro-rule-regex"));
    require(list && add && remove && regex && has_label(&macros, "Macro rules") &&
        has_label(&macros, "Rule ID") && add->GetLabel() == "Add rule" &&
        remove->GetLabel() == "Remove rule", "Macro rule controls differ from GTK3");
    click(add);
    require(list->GetCount() == 3 && list->GetString(2) == "rule4" &&
        regex->GetValue().empty(), "New macro must use the next number and empty regex");
    click(remove);
    require(list->GetSelection() == 1 && list->GetStringSelection() == "rule3",
        "Removing a macro must select its neighbor");
    auto *action = dynamic_cast<wxChoice *>(find_named(&macros, "macro-rule-action"));
    auto *command = dynamic_cast<wxTextCtrl *>(find_named(&macros, "macro-command"));
    auto *add_argument = dynamic_cast<wxButton *>(find_named(&macros, "macro-add-argument"));
    require(action && command && add_argument, "Macro command editor is missing");
    action->SetSelection(1);
    wxCommandEvent action_changed(wxEVT_CHOICE, action->GetId());
    action_changed.SetEventObject(action);
    action->GetEventHandler()->ProcessEvent(action_changed);
    command->SetValue("echo");
    click(add_argument);
    click(add_argument);
    auto *first_argument = dynamic_cast<wxTextCtrl *>(find_named(&macros, "macro-argument-0"));
    auto *second_argument = dynamic_cast<wxTextCtrl *>(find_named(&macros, "macro-argument-1"));
    auto *move_argument = dynamic_cast<wxButton *>(find_named(&macros, "macro-argument-1-move-up"));
    require(first_argument && second_argument && move_argument,
        "Macro arguments need independent editable rows and controls");
    require(move_argument->GetLabel() == wxString::FromUTF8("↑"),
        "Moving an argument must have a visible up arrow in every locale");
    first_argument->SetValue("first");
    second_argument->SetValue("second");
    click(move_argument);
    wxYield();
    wxString reason;
    require(macros.apply(&store, &reason), "Macro command edits must validate");
    const auto *saved_command = std::get_if<elder_terms::MacroCommandAction>(&store.macro_rules[1].action);
    require(saved_command && saved_command->command == "echo" &&
        saved_command->arguments == std::vector<std::string>{"second", "first"},
        "Argument buttons must preserve order and values");

    elder_terms::WxLauncherRules links(frame, false, []() {});
    store.hyperlink_settings_configured = true;
    store.hyperlink_rules.clear();
    links.load(store);
    auto *link_list = dynamic_cast<wxListBox *>(find_named(&links, "hyperlink-rule-list"));
    auto *link_add = dynamic_cast<wxButton *>(find_named(&links, "hyperlink-add-rule"));
    auto *link_regex = dynamic_cast<wxTextCtrl *>(find_named(&links, "hyperlink-rule-regex"));
    auto *link_command = dynamic_cast<wxTextCtrl *>(find_named(&links, "hyperlink-rule-command"));
    auto *source = dynamic_cast<wxChoice *>(find_named(&links, "hyperlink-source"));
    auto *boundary = dynamic_cast<wxChoice *>(find_named(&links, "hyperlink-boundary"));
    auto *validation = dynamic_cast<wxChoice *>(find_named(&links, "hyperlink-validation"));
    auto *path = dynamic_cast<wxTextCtrl *>(find_named(&links, "hyperlink-path"));
    require(link_list && link_add && link_regex && link_command && source && boundary &&
        validation && path && has_label(&links, "Rules") &&
        source->GetString(0) == "OSC 8 target" &&
        source->GetString(1) == "Visible terminal text" &&
        boundary->GetString(1) == "Whitespace, punctuation or line ends" &&
        validation->GetString(1) == "Existing local file or directory",
        "Link rule choices differ from GTK3");
    click(link_add);
    require(link_regex->GetValue().empty() && link_command->GetValue().empty() &&
        !boundary->IsEnabled() && !path->IsEnabled(),
        "New OSC 8 link must start empty with conditional controls disabled");
    source->SetSelection(1);
    wxCommandEvent source_changed(wxEVT_CHOICE, source->GetId());
    source_changed.SetEventObject(source);
    source->GetEventHandler()->ProcessEvent(source_changed);
    require(boundary->IsEnabled(), "Text boundaries must be editable for visible text");
    boundary->SetSelection(1);
    wxCommandEvent boundary_changed(wxEVT_CHOICE, boundary->GetId());
    boundary_changed.SetEventObject(boundary);
    boundary->GetEventHandler()->ProcessEvent(boundary_changed);
    link_regex->SetValue("example");
    link_command->SetValue("xdg-open");
    require(links.apply(&store, &reason) && store.hyperlink_rules.size() == 1 &&
        store.hyperlink_rules[0].whole_token &&
        store.hyperlink_rules[0].recognition_source ==
            elder_terms::HyperlinkRecognitionSource::terminal_text,
        "Link source and boundaries must survive saving");
    elder_terms::initialize_localization(elder_terms::ApplicationUiLanguage::japanese);
    elder_terms::WxLauncherRules translated(frame, true, []() {});
    translated.load(store);
    require(has_label(&translated, wxString::FromUTF8("マクロルール")) &&
        has_label(&translated, wxString::FromUTF8("ルールID")),
        "Macro editor must use the Japanese application catalog");
    std::exit(0);
  }
};

wxIMPLEMENT_APP(RulesTest);
