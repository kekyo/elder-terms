// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-rules.h"
#include <set>

#include <algorithm>
#include <array>
#include <wx/button.h>
#include <wx/checklst.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/listbox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace elder_terms {

struct WxLauncherRules::Impl {
  bool macros;
  bool loading = false;
  bool dirty = false;
  bool inherited = false;
  int selected = wxNOT_FOUND;
  std::function<void()> changed;
  std::vector<MacroRule> macro_rules;
  std::vector<HyperlinkActionRule> link_rules;
  wxListBox *list = nullptr;
  wxButton *move_up = nullptr;
  wxButton *move_down = nullptr;
  wxTextCtrl *id = nullptr;
  wxTextCtrl *regex = nullptr;
  wxChoice *action = nullptr;
  wxTextCtrl *value = nullptr;
  wxTextCtrl *arguments = nullptr;
  wxChoice *source = nullptr;
  wxChoice *validation = nullptr;
  wxTextCtrl *path = nullptr;
  wxCheckBox *whole = nullptr;
  wxCheckBox *enabled = nullptr;

  void save_selected() {
    if (loading || selected == wxNOT_FOUND) return;
    if (macros && static_cast<std::size_t>(selected) < macro_rules.size()) {
      auto &rule = macro_rules[selected];
      rule.id = id->GetValue().utf8_string();
      rule.pattern = regex->GetValue().utf8_string();
      if (action->GetSelection() == 0) rule.action = MacroSendAction{value->GetValue().utf8_string()};
      else rule.action = MacroCommandAction{value->GetValue().utf8_string(), lines(arguments->GetValue())};
      list->SetString(selected, wxString::FromUTF8(rule.id));
    } else if (!macros && static_cast<std::size_t>(selected) < link_rules.size()) {
      auto &rule = link_rules[selected];
      rule.id = id->GetValue().utf8_string();
      rule.pattern = regex->GetValue().utf8_string();
      rule.command = value->GetValue().utf8_string();
      rule.arguments = lines(arguments->GetValue());
      rule.recognition_source = source->GetSelection() == 1
          ? HyperlinkRecognitionSource::terminal_text : HyperlinkRecognitionSource::osc8;
      rule.path_validation = validation->GetSelection() == 1
          ? HyperlinkPathValidation::existing_local_path : HyperlinkPathValidation::none;
      rule.path_template = path->GetValue().utf8_string();
      rule.whole_token = whole->GetValue();
      list->SetString(selected, wxString::FromUTF8(rule.id));
    }
  }

  static std::vector<std::string> lines(const wxString &text) {
    std::vector<std::string> result;
    const auto value = std::string(text.utf8_string());
    for (std::size_t start = 0; start < value.size();) {
      const auto end = value.find('\n', start);
      auto line = value.substr(start, end == std::string::npos ? end : end - start);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty()) result.push_back(std::move(line));
      if (end == std::string::npos) break;
      start = end + 1;
    }
    return result;
  }

  static wxString joined(const std::vector<std::string> &values) {
    wxString result;
    for (const auto &value : values) {
      if (!result.empty()) result += "\n";
      result += wxString::FromUTF8(value);
    }
    return result;
  }

  void show_selected() {
    loading = true;
    const bool available = selected != wxNOT_FOUND;
    move_up->Enable(available && selected > 0);
    move_down->Enable(available && static_cast<std::size_t>(selected + 1) <
        (macros ? macro_rules.size() : link_rules.size()));
    for (wxWindow *control : std::array<wxWindow *, 9>{id, regex, action, value,
                              arguments, source, validation, path, whole})
      if (control) control->Enable(available);
    if (available && macros) {
      const auto &rule = macro_rules[selected];
      id->ChangeValue(wxString::FromUTF8(rule.id));
      regex->ChangeValue(wxString::FromUTF8(rule.pattern));
      if (const auto *send = std::get_if<MacroSendAction>(&rule.action)) {
        action->SetSelection(0);
        value->ChangeValue(wxString::FromUTF8(send->text));
        arguments->ChangeValue("");
      } else {
        const auto &command = std::get<MacroCommandAction>(rule.action);
        action->SetSelection(1);
        value->ChangeValue(wxString::FromUTF8(command.command));
        arguments->ChangeValue(joined(command.arguments));
      }
    } else if (available) {
      const auto &rule = link_rules[selected];
      id->ChangeValue(wxString::FromUTF8(rule.id));
      regex->ChangeValue(wxString::FromUTF8(rule.pattern));
      value->ChangeValue(wxString::FromUTF8(rule.command));
      arguments->ChangeValue(joined(rule.arguments));
      source->SetSelection(rule.recognition_source == HyperlinkRecognitionSource::terminal_text ? 1 : 0);
      validation->SetSelection(rule.path_validation == HyperlinkPathValidation::existing_local_path ? 1 : 0);
      path->ChangeValue(wxString::FromUTF8(rule.path_template));
      whole->SetValue(rule.whole_token);
    } else {
      id->ChangeValue("");
      regex->ChangeValue("");
      value->ChangeValue("");
      arguments->ChangeValue("");
      if (path) path->ChangeValue("");
    }
    loading = false;
  }

  void mark_changed() {
    if (loading) return;
    save_selected();
    dirty = true;
    inherited = false;
    changed();
  }
};

WxLauncherRules::WxLauncherRules(wxWindow *parent, bool macros,
                                 std::function<void()> changed)
    : wxPanel(parent), impl(std::make_unique<Impl>()) {
  impl->macros = macros;
  impl->changed = std::move(changed);
  const auto gap = FromDIP(8);
  auto *vertical = new wxBoxSizer(wxVERTICAL);
  impl->list = new wxListBox(this, wxID_ANY);
  impl->list->SetName(macros ? "macro-rule-list" : "hyperlink-rule-list");
  impl->list->SetMinSize(FromDIP(wxSize(220, 90)));
  vertical->Add(impl->list, 0, wxEXPAND);
  auto *buttons = new wxBoxSizer(wxHORIZONTAL);
  auto *add = new wxButton(this, wxID_ADD);
  auto *remove = new wxButton(this, wxID_REMOVE);
  impl->move_up = new wxButton(this, wxID_ANY, _("Move up"));
  impl->move_down = new wxButton(this, wxID_ANY, _("Move down"));
  impl->move_up->SetName(macros ? "macro-move-up" : "hyperlink-move-up");
  impl->move_down->SetName(macros ? "macro-move-down" : "hyperlink-move-down");
  buttons->Add(add);
  buttons->Add(remove, 0, wxLEFT, gap);
  buttons->Add(impl->move_up, 0, wxLEFT, gap);
  buttons->Add(impl->move_down, 0, wxLEFT, gap);
  if (!macros) {
    auto *reset = new wxButton(this, wxID_ANY, _("Inherit built-in links"));
    buttons->Add(reset, 0, wxLEFT, gap);
    reset->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      impl->link_rules = default_hyperlink_action_rules();
      impl->enabled->SetValue(true);
      impl->loading = true;
      impl->list->Clear();
      for (const auto &rule : impl->link_rules) impl->list->Append(wxString::FromUTF8(rule.id));
      impl->selected = wxNOT_FOUND;
      impl->show_selected();
      impl->loading = false;
      impl->dirty = true;
      impl->inherited = true;
      impl->changed();
    });
  }
  vertical->Add(buttons, 0, wxTOP | wxBOTTOM, gap);
  auto *form = new wxFlexGridSizer(2, gap, gap);
  form->AddGrowableCol(1);
  const auto row = [this, form](const wxString &label, wxWindow *control) {
    form->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    form->Add(control, 1, wxEXPAND);
  };
  impl->id = new wxTextCtrl(this, wxID_ANY);
  impl->id->SetName(macros ? "macro-rule-id" : "hyperlink-rule-id");
  row(_("Identifier"), impl->id);
  impl->regex = new wxTextCtrl(this, wxID_ANY);
  row(_("Regular expression"), impl->regex);
  if (macros) {
    impl->action = new wxChoice(this, wxID_ANY);
    impl->action->Append(_("Send text"));
    impl->action->Append(_("Run command"));
    row(_("Action"), impl->action);
  } else {
    impl->enabled = new wxCheckBox(this, wxID_ANY, _("Enable link actions"));
    vertical->Add(impl->enabled, 0, wxBOTTOM, gap);
    impl->source = new wxChoice(this, wxID_ANY);
    impl->source->Append(_("OSC 8"));
    impl->source->Append(_("Terminal text"));
    row(_("Recognition source"), impl->source);
  }
  impl->value = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                               macros ? wxTE_MULTILINE : 0);
  row(macros ? _("Text or command") : _("Command"), impl->value);
  impl->arguments = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                    FromDIP(wxSize(-1, 70)), wxTE_MULTILINE);
  row(_("Arguments (one per line)"), impl->arguments);
  if (!macros) {
    impl->validation = new wxChoice(this, wxID_ANY);
    impl->validation->Append(_("None"));
    impl->validation->Append(_("Existing local path"));
    row(_("Path validation"), impl->validation);
    impl->path = new wxTextCtrl(this, wxID_ANY);
    row(_("Path template"), impl->path);
    impl->whole = new wxCheckBox(this, wxID_ANY, _("Match whole token"));
    form->AddSpacer(1);
    form->Add(impl->whole);
  }
  vertical->Add(form, 0, wxEXPAND);
  SetSizer(vertical);
  impl->list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) {
    impl->save_selected();
    impl->selected = impl->list->GetSelection();
    impl->show_selected();
  });
  for (auto *field : {impl->id, impl->regex, impl->value, impl->arguments, impl->path})
    if (field) field->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { impl->mark_changed(); });
  for (auto *field : {impl->action, impl->source, impl->validation})
    if (field) field->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { impl->mark_changed(); });
  for (auto *field : {impl->enabled, impl->whole})
    if (field) field->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) { impl->mark_changed(); });
  add->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    auto id = std::string("rule");
    for (unsigned i = 1;; ++i) {
      id = "rule" + std::to_string(i);
      const auto exists = impl->macros
          ? std::any_of(impl->macro_rules.begin(), impl->macro_rules.end(),
              [&id](const MacroRule &rule) { return rule.id == id; })
          : std::any_of(impl->link_rules.begin(), impl->link_rules.end(),
              [&id](const HyperlinkActionRule &rule) { return rule.id == id; });
      if (!exists) break;
    }
    if (impl->macros) impl->macro_rules.push_back({id, ".*", MacroSendAction{""}});
    else {
      HyperlinkActionRule rule;
      rule.id = id;
      rule.pattern = ".*";
      rule.command = "xdg-open";
      impl->link_rules.push_back(std::move(rule));
    }
    impl->list->Append(wxString::FromUTF8(id));
    impl->selected = static_cast<int>(impl->list->GetCount()) - 1;
    impl->list->SetSelection(impl->selected);
    impl->show_selected();
    impl->mark_changed();
  });
  remove->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    if (impl->selected == wxNOT_FOUND) return;
    const auto index = impl->selected;
    if (impl->macros) impl->macro_rules.erase(impl->macro_rules.begin() + index);
    else impl->link_rules.erase(impl->link_rules.begin() + index);
    impl->list->Delete(index);
    impl->selected = wxNOT_FOUND;
    impl->show_selected();
    impl->mark_changed();
  });
  const auto move = [this](int offset) {
    const auto source = impl->selected;
    const auto destination = source + offset;
    const auto count = impl->macros ? impl->macro_rules.size() : impl->link_rules.size();
    if (source == wxNOT_FOUND || destination < 0 ||
        static_cast<std::size_t>(destination) >= count) return;
    impl->save_selected();
    if (impl->macros) std::swap(impl->macro_rules[source], impl->macro_rules[destination]);
    else std::swap(impl->link_rules[source], impl->link_rules[destination]);
    impl->list->SetString(source, impl->macros
        ? wxString::FromUTF8(impl->macro_rules[source].id)
        : wxString::FromUTF8(impl->link_rules[source].id));
    impl->list->SetString(destination, impl->macros
        ? wxString::FromUTF8(impl->macro_rules[destination].id)
        : wxString::FromUTF8(impl->link_rules[destination].id));
    impl->selected = destination;
    impl->list->SetSelection(destination);
    impl->show_selected();
    impl->mark_changed();
  };
  impl->move_up->Bind(wxEVT_BUTTON, [move](wxCommandEvent &) { move(-1); });
  impl->move_down->Bind(wxEVT_BUTTON, [move](wxCommandEvent &) { move(1); });
  impl->show_selected();
}

WxLauncherRules::~WxLauncherRules() = default;

void WxLauncherRules::load(const SettingsStore &store) {
  impl->loading = true;
  impl->dirty = false;
  impl->inherited = !store.hyperlink_settings_configured;
  impl->macro_rules = store.macro_rules;
  impl->link_rules = store.hyperlink_settings_configured
      ? store.hyperlink_rules : default_hyperlink_action_rules();
  if (impl->enabled) impl->enabled->SetValue(store.hyperlink_actions_enabled);
  impl->list->Clear();
  if (impl->macros) {
    for (const auto &rule : impl->macro_rules) impl->list->Append(wxString::FromUTF8(rule.id));
  } else {
    for (const auto &rule : impl->link_rules) impl->list->Append(wxString::FromUTF8(rule.id));
  }
  impl->selected = impl->list->IsEmpty() ? wxNOT_FOUND : 0;
  if (impl->selected != wxNOT_FOUND) impl->list->SetSelection(impl->selected);
  impl->show_selected();
  impl->loading = false;
}

bool WxLauncherRules::apply(SettingsStore *store, wxString *reason) {
  if (!impl->dirty) return true;
  impl->save_selected();
  std::string detail;
  const auto duplicate = [](const auto &rules) {
    std::set<std::string> ids;
    for (const auto &rule : rules)
      if (!ids.insert(rule.id).second) return true;
    return false;
  };
  if (impl->macros ? duplicate(impl->macro_rules) : duplicate(impl->link_rules)) {
    *reason = impl->macros ? _("Duplicate macro ID") : _("Duplicate hyperlink ID");
    return false;
  }
  if (impl->macros) {
    for (const auto &rule : impl->macro_rules)
      if (!macro_rule_is_valid(rule, &detail)) {
        *reason = wxString::FromUTF8("Invalid macro " + rule.id + ": " + detail);
        return false;
      }
    set_macro_rules(store, impl->macro_rules);
  } else if (impl->inherited) {
    reset_hyperlink_actions(store);
  } else {
    for (const auto &rule : impl->link_rules)
      if (!hyperlink_action_rule_is_valid(rule, &detail)) {
        *reason = wxString::FromUTF8("Invalid hyperlink " + rule.id + ": " + detail);
        return false;
      }
    set_hyperlink_actions(store, impl->enabled->GetValue(), impl->link_rules);
  }
  return true;
}

} // namespace elder_terms
