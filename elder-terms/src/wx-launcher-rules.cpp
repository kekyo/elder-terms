// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-rules.h"
#include "wx-setting-controls.h"
#include <set>

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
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
  WxLauncherRules *owner = nullptr;
  bool macros;
  bool loading = false;
  bool dirty = false;
  bool inherited = false;
  int selected = wxNOT_FOUND;
  unsigned next_number = 1;
  std::function<void()> changed;
  std::vector<MacroRule> macro_rules;
  std::vector<HyperlinkActionRule> link_rules;
  wxListBox *list = nullptr;
  wxButton *remove = nullptr;
  wxButton *move_up = nullptr;
  wxButton *move_down = nullptr;
  wxTextCtrl *id = nullptr;
  wxTextCtrl *regex = nullptr;
  wxChoice *action = nullptr;
  wxTextCtrl *send = nullptr;
  wxTextCtrl *value = nullptr;
  wxPanel *arguments_panel = nullptr;
  wxPanel *arguments_rows = nullptr;
  wxBoxSizer *arguments_box = nullptr;
  wxButton *add_argument = nullptr;
  std::vector<wxTextCtrl *> argument_controls;
  wxStaticText *send_label = nullptr;
  wxStaticText *command_label = nullptr;
  wxStaticText *arguments_label = nullptr;
  wxChoice *source = nullptr;
  wxChoice *validation = nullptr;
  wxTextCtrl *path = nullptr;
  wxChoice *whole = nullptr;
  wxChoice *enabled = nullptr;
  wxStaticText *validation_message = nullptr;

  std::vector<std::string> arguments() const {
    std::vector<std::string> result;
    for (const auto *entry : argument_controls)
      result.emplace_back(entry->GetValue().utf8_string());
    return result;
  }

  void save_selected() {
    if (loading || selected == wxNOT_FOUND) return;
    if (macros && static_cast<std::size_t>(selected) < macro_rules.size()) {
      auto &rule = macro_rules[selected];
      rule.id = id->GetValue().utf8_string();
      rule.pattern = regex->GetValue().utf8_string();
      if (action->GetSelection() == 0) rule.action = MacroSendAction{send->GetValue().utf8_string()};
      else rule.action = MacroCommandAction{value->GetValue().utf8_string(), arguments()};
      list->SetString(selected, wxString::FromUTF8(rule.id));
    } else if (!macros && static_cast<std::size_t>(selected) < link_rules.size()) {
      auto &rule = link_rules[selected];
      rule.id = id->GetValue().utf8_string();
      rule.pattern = regex->GetValue().utf8_string();
      rule.command = value->GetValue().utf8_string();
      rule.arguments = arguments();
      rule.recognition_source = source->GetSelection() == 1
          ? HyperlinkRecognitionSource::terminal_text : HyperlinkRecognitionSource::osc8;
      rule.path_validation = validation->GetSelection() == 1
          ? HyperlinkPathValidation::existing_local_path : HyperlinkPathValidation::none;
      rule.path_template = path->GetValue().utf8_string();
      rule.whole_token = whole->GetSelection() == 1;
      list->SetString(selected, wxString::FromUTF8(rule.id));
    }
  }


  void update_next_number() {
    next_number = 1;
    const auto read = [this](const std::string &id) {
      if (!id.starts_with("rule")) return;
      const auto suffix = std::string_view(id).substr(4);
      unsigned number = 0;
      const auto [end, error] = std::from_chars(suffix.data(), suffix.data() + suffix.size(), number);
      if (error == std::errc{} && end == suffix.data() + suffix.size() &&
          number < std::numeric_limits<unsigned>::max())
        next_number = std::max(next_number, number + 1);
    };
    if (macros) for (const auto &rule : macro_rules) read(rule.id);
    else for (const auto &rule : link_rules) read(rule.id);
  }

  std::vector<std::string> selected_arguments() const {
    if (selected == wxNOT_FOUND) return {};
    if (macros) {
      const auto *command = std::get_if<MacroCommandAction>(&macro_rules[selected].action);
      return command ? command->arguments : std::vector<std::string>{};
    }
    return link_rules[selected].arguments;
  }

  void rebuild_arguments() {
    arguments_box->Clear(true);
    argument_controls.clear();
    const auto values = selected_arguments();
    for (std::size_t index = 0; index < values.size(); ++index) {
      auto *row = new wxPanel(arguments_rows);
      auto *line = new wxBoxSizer(wxHORIZONTAL);
      auto *entry = new wxTextCtrl(row, wxID_ANY, wxString::FromUTF8(values[index]));
      entry->SetName(wxString::Format(macros ? "macro-argument-%zu" :
          "hyperlink-argument-%zu", index));
      argument_controls.push_back(entry);
      line->Add(entry, 1, wxEXPAND);
      const auto button = [this, row, line, index, count = values.size()](
          const wxString &label, const char *name, int offset) {
        auto *control = new wxButton(row, wxID_ANY, label, wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        control->SetName(wxString::Format(macros ? "macro-argument-%zu-%s" :
            "hyperlink-argument-%zu-%s", index, name));
        control->Enable(offset == -2 || (offset == -1 && index > 0) ||
                        (offset == 1 && index + 1 < count));
        control->Bind(wxEVT_BUTTON, [this, index, offset](wxCommandEvent &) {
          save_selected();
          auto *values = macros
              ? &std::get<MacroCommandAction>(macro_rules[selected].action).arguments
              : &link_rules[selected].arguments;
          if (offset == -2) values->erase(values->begin() + index);
          else std::swap((*values)[index], (*values)[index + offset]);
          dirty = true;
          inherited = false;
          changed();
          owner->CallAfter([this]() { show_selected(); });
        });
        line->Add(control, 0, wxLEFT, 4);
      };
      button(wxString::FromUTF8("↑"), "move-up", -1);
      button(wxString::FromUTF8("↓"), "move-down", 1);
      button(wxString::FromUTF8("−"), "remove", -2);
      entry->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { mark_changed(); });
      row->SetSizer(line);
      arguments_box->Add(row, 0, wxEXPAND | wxBOTTOM, 4);
    }
  }

  void update_validation() {
    if (selected == wxNOT_FOUND) {
      validation_message->SetLabel("");
      return;
    }
    std::string reason;
    const bool valid = macros ? macro_rule_is_valid(macro_rules[selected], &reason) :
        hyperlink_action_rule_is_valid(link_rules[selected], &reason);
    validation_message->SetLabel(valid ? wxString() : wxString::FromUTF8(reason));
  }

  void show_selected() {
    loading = true;
    const bool available = selected != wxNOT_FOUND;
    remove->Enable(available);
    move_up->Enable(available && selected > 0);
    move_down->Enable(available && static_cast<std::size_t>(selected + 1) <
        (macros ? macro_rules.size() : link_rules.size()));
    for (wxWindow *control : std::array<wxWindow *, 8>{id, regex, action, value,
                              send, source, validation, whole})
      if (control) control->Enable(available);
    if (add_argument) add_argument->Enable(available);
    if (available && macros) {
      const auto &rule = macro_rules[selected];
      id->ChangeValue(wxString::FromUTF8(rule.id));
      regex->ChangeValue(wxString::FromUTF8(rule.pattern));
      if (const auto *send = std::get_if<MacroSendAction>(&rule.action)) {
        action->SetSelection(0);
        this->send->ChangeValue(wxString::FromUTF8(send->text));
        value->ChangeValue("");
      } else {
        const auto &command = std::get<MacroCommandAction>(rule.action);
        action->SetSelection(1);
        value->ChangeValue(wxString::FromUTF8(command.command));
        this->send->ChangeValue("");
      }
    } else if (available) {
      const auto &rule = link_rules[selected];
      id->ChangeValue(wxString::FromUTF8(rule.id));
      regex->ChangeValue(wxString::FromUTF8(rule.pattern));
      value->ChangeValue(wxString::FromUTF8(rule.command));
      source->SetSelection(rule.recognition_source == HyperlinkRecognitionSource::terminal_text ? 1 : 0);
      validation->SetSelection(rule.path_validation == HyperlinkPathValidation::existing_local_path ? 1 : 0);
      path->ChangeValue(wxString::FromUTF8(rule.path_template));
      whole->SetSelection(rule.whole_token ? 1 : 0);
    } else {
      id->ChangeValue("");
      regex->ChangeValue("");
      value->ChangeValue("");
      if (send) send->ChangeValue("");
      if (path) path->ChangeValue("");
    }
    const bool command_mode = available && (!macros || action->GetSelection() == 1);
    if (send) {
      send->Show(available && !command_mode);
      send_label->Show(available && !command_mode);
    }
    value->Show(command_mode);
    command_label->Show(command_mode);
    arguments_panel->Show(command_mode);
    arguments_label->Show(command_mode);
    if (path) path->Enable(available && validation->GetSelection() == 1);
    if (whole) whole->Enable(available && source->GetSelection() == 1);
    if (add_argument) add_argument->Enable(command_mode);
    rebuild_arguments();
    update_validation();
    // The initial draft loads before wxNotebook has allocated the page.
    // Laying out a multiline control at that point can shrink it below the
    // minimum scrollbar height. Let the first allocation size the controls.
    auto *editor = arguments_panel->GetParent();
    if (editor->IsShownOnScreen()) {
      editor->GetParent()->FitInside();
      editor->GetParent()->Layout();
      editor->Layout();
    }
    loading = false;
  }

  void mark_changed() {
    if (loading) return;
    save_selected();
    update_validation();
    dirty = true;
    inherited = false;
    changed();
  }
};

WxLauncherRules::WxLauncherRules(wxWindow *parent, bool macros,
                                 std::function<void()> changed)
    : wxPanel(parent), impl(std::make_unique<Impl>()) {
  impl->macros = macros;
  impl->owner = this;
  impl->changed = std::move(changed);
  const auto gap = FromDIP(8);
  auto *vertical = new wxBoxSizer(wxVERTICAL);
  if (!macros) {
    vertical->Add(new wxStaticText(this, wxID_ANY,
        wx_ui_text("Link actions")), 0, wxBOTTOM, gap);
    impl->enabled = new wxChoice(this, wxID_ANY);
    impl->enabled->SetName("hyperlink-enabled");
    impl->enabled->Append(wx_ui_text("Enabled"));
    impl->enabled->Append(wx_ui_text("Disabled"));
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    line->Add(impl->enabled, 0, wxRIGHT, gap);
    auto *reset = new wxButton(this, wxID_ANY, wx_ui_text("Restore defaults"));
    reset->SetName("hyperlink-restore-defaults");
    line->Add(reset);
    vertical->Add(line, 0, wxBOTTOM, gap);
    reset->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      impl->link_rules = default_hyperlink_action_rules();
      impl->enabled->SetSelection(0);
      impl->loading = true;
      impl->list->Clear();
      for (const auto &rule : impl->link_rules) impl->list->Append(wxString::FromUTF8(rule.id));
      impl->selected = impl->list->IsEmpty() ? wxNOT_FOUND : 0;
      if (impl->selected != wxNOT_FOUND) impl->list->SetSelection(impl->selected);
      impl->update_next_number();
      impl->show_selected();
      impl->loading = false;
      impl->dirty = true;
      impl->inherited = true;
      impl->changed();
    });
  }
  vertical->Add(new wxStaticText(this, wxID_ANY,
      wx_ui_text(macros ? "Macro rules" : "Rules")), 0, wxBOTTOM, gap);
  impl->list = new wxListBox(this, wxID_ANY);
  impl->list->SetName(macros ? "macro-rule-list" : "hyperlink-rule-list");
  impl->list->SetMinSize(FromDIP(wxSize(220, 90)));
  vertical->Add(impl->list, 0, wxEXPAND);
  auto *buttons = new wxBoxSizer(wxHORIZONTAL);
  auto *add = new wxButton(this, wxID_ADD, wx_ui_text("Add rule"));
  impl->remove = new wxButton(this, wxID_REMOVE, wx_ui_text("Remove rule"));
  add->SetName(macros ? "macro-add-rule" : "hyperlink-add-rule");
  impl->remove->SetName(macros ? "macro-remove-rule" : "hyperlink-remove-rule");
  impl->move_up = new wxButton(this, wxID_ANY, wx_ui_text("Move up"));
  impl->move_down = new wxButton(this, wxID_ANY, wx_ui_text("Move down"));
  impl->move_up->SetName(macros ? "macro-move-up" : "hyperlink-move-up");
  impl->move_down->SetName(macros ? "macro-move-down" : "hyperlink-move-down");
  buttons->Add(add);
  buttons->Add(impl->remove, 0, wxLEFT, gap);
  buttons->Add(impl->move_up, 0, wxLEFT, gap);
  buttons->Add(impl->move_down, 0, wxLEFT, gap);
  vertical->Add(buttons, 0, wxTOP | wxBOTTOM, gap);
  auto *form = new wxFlexGridSizer(2, gap, gap);
  form->AddGrowableCol(1);
  const auto row = [this, form](const wxString &label, wxWindow *control) {
    auto *caption = new wxStaticText(this, wxID_ANY, label);
    form->Add(caption, 0, wxALIGN_CENTER_VERTICAL);
    form->Add(control, 1, wxEXPAND);
    return caption;
  };
  impl->id = new wxTextCtrl(this, wxID_ANY);
  impl->id->SetName(macros ? "macro-rule-id" : "hyperlink-rule-id");
  row(wx_ui_text("Rule ID"), impl->id);
  if (!macros) {
    impl->source = new wxChoice(this, wxID_ANY);
    impl->source->SetName("hyperlink-source");
    impl->source->Append(wx_ui_text("OSC 8 target"));
    impl->source->Append(wx_ui_text("Visible terminal text"));
    row(wx_ui_text("Recognition source"), impl->source);
  }
  impl->regex = new wxTextCtrl(this, wxID_ANY);
  impl->regex->SetName(macros ? "macro-rule-regex" : "hyperlink-rule-regex");
  row(wx_ui_text("Regular expression"), impl->regex);
  if (macros) {
    impl->action = new wxChoice(this, wxID_ANY);
    impl->action->SetName("macro-rule-action");
    impl->action->Append(wx_ui_text("Send text"));
    impl->action->Append(wx_ui_text("Run command"));
    row(wx_ui_text("Action"), impl->action);
    impl->send = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                 FromDIP(wxSize(-1, 80)), wxTE_MULTILINE);
    impl->send->SetName("macro-send-text");
    impl->send_label = row(wx_ui_text("Text to send"), impl->send);
  }
  impl->value = new wxTextCtrl(this, wxID_ANY);
  impl->value->SetName(macros ? "macro-command" : "hyperlink-rule-command");
  impl->value->SetToolTip(wx_ui_text("The command is executed directly without a shell. Capture templates are expanded only in arguments."));
  impl->command_label = row(wx_ui_text("Command"), impl->value);
  impl->arguments_panel = new wxPanel(this);
  auto *argument_layout = new wxBoxSizer(wxVERTICAL);
  impl->arguments_rows = new wxPanel(impl->arguments_panel);
  impl->arguments_box = new wxBoxSizer(wxVERTICAL);
  impl->arguments_rows->SetSizer(impl->arguments_box);
  argument_layout->Add(impl->arguments_rows, 0, wxEXPAND);
  impl->add_argument = new wxButton(impl->arguments_panel, wxID_ANY, wx_ui_text("Add argument"));
  impl->add_argument->SetName(macros ? "macro-add-argument" : "hyperlink-add-argument");
  argument_layout->Add(impl->add_argument, 0, wxTOP, gap);
  impl->arguments_panel->SetSizer(argument_layout);
  impl->arguments_label = row(wx_ui_text("Arguments"), impl->arguments_panel);
  if (!macros) {
    impl->validation = new wxChoice(this, wxID_ANY);
    impl->validation->SetName("hyperlink-validation");
    impl->validation->Append(wx_ui_text("Do not validate"));
    impl->validation->Append(wx_ui_text("Existing local file or directory"));
    row(wx_ui_text("Path validation"), impl->validation);
    impl->path = new wxTextCtrl(this, wxID_ANY);
    impl->path->SetName("hyperlink-path");
    impl->path->SetToolTip(wx_ui_text("Path validation requires an absolute expanded path. Relative paths are rejected."));
    row(wx_ui_text("Path template"), impl->path);
    impl->whole = new wxChoice(this, wxID_ANY);
    impl->whole->SetName("hyperlink-boundary");
    impl->whole->Append(wx_ui_text("Partial match"));
    impl->whole->Append(wx_ui_text("Whitespace, punctuation or line ends"));
    row(wx_ui_text("Text boundaries"), impl->whole);
  }
  vertical->Add(form, 0, wxEXPAND);
  impl->validation_message = new wxStaticText(this, wxID_ANY, "");
  impl->validation_message->SetName(macros ? "macro-rule-error" : "hyperlink-rule-error");
  impl->validation_message->SetForegroundColour(*wxRED);
  vertical->Add(impl->validation_message, 0, wxTOP | wxEXPAND, gap);
  SetSizer(vertical);
  impl->list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) {
    impl->save_selected();
    impl->selected = impl->list->GetSelection();
    impl->show_selected();
  });
  for (auto *field : {impl->id, impl->regex, impl->send, impl->value, impl->path})
    if (field) field->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { impl->mark_changed(); });
  for (auto *field : {impl->action, impl->source, impl->validation, impl->whole})
    if (field) field->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
      impl->mark_changed();
      impl->show_selected();
    });
  if (impl->enabled) impl->enabled->Bind(wxEVT_CHOICE,
      [this](wxCommandEvent &) { impl->mark_changed(); });
  add->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    std::string id;
    for (;;) {
      id = "rule" + std::to_string(impl->next_number++);
      const auto exists = impl->macros
          ? std::any_of(impl->macro_rules.begin(), impl->macro_rules.end(),
              [&id](const MacroRule &rule) { return rule.id == id; })
          : std::any_of(impl->link_rules.begin(), impl->link_rules.end(),
              [&id](const HyperlinkActionRule &rule) { return rule.id == id; });
      if (!exists) break;
    }
    if (impl->macros) impl->macro_rules.push_back({id, "", MacroSendAction{""}});
    else {
      HyperlinkActionRule rule;
      rule.id = id;
      rule.pattern = "";
      rule.command = "";
      impl->link_rules.push_back(std::move(rule));
    }
    impl->list->Append(wxString::FromUTF8(id));
    impl->selected = static_cast<int>(impl->list->GetCount()) - 1;
    impl->list->SetSelection(impl->selected);
    impl->show_selected();
    impl->mark_changed();
  });
  impl->remove->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    if (impl->selected == wxNOT_FOUND) return;
    const auto index = impl->selected;
    if (impl->macros) impl->macro_rules.erase(impl->macro_rules.begin() + index);
    else impl->link_rules.erase(impl->link_rules.begin() + index);
    impl->list->Delete(index);
    const auto remaining = impl->macros ? impl->macro_rules.size() : impl->link_rules.size();
    impl->selected = remaining == 0 ? wxNOT_FOUND :
        std::min(index, static_cast<int>(remaining) - 1);
    if (impl->selected != wxNOT_FOUND) impl->list->SetSelection(impl->selected);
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
  impl->add_argument->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    if (impl->selected == wxNOT_FOUND) return;
    impl->save_selected();
    if (impl->macros) {
      auto *command = std::get_if<MacroCommandAction>(&impl->macro_rules[impl->selected].action);
      if (!command) return;
      command->arguments.emplace_back();
    } else impl->link_rules[impl->selected].arguments.emplace_back();
    impl->show_selected();
    impl->mark_changed();
  });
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
  if (impl->enabled) impl->enabled->SetSelection(store.hyperlink_actions_enabled ? 0 : 1);
  impl->list->Clear();
  if (impl->macros) {
    for (const auto &rule : impl->macro_rules) impl->list->Append(wxString::FromUTF8(rule.id));
  } else {
    for (const auto &rule : impl->link_rules) impl->list->Append(wxString::FromUTF8(rule.id));
  }
  impl->selected = impl->list->IsEmpty() ? wxNOT_FOUND : 0;
  if (impl->selected != wxNOT_FOUND) impl->list->SetSelection(impl->selected);
  impl->update_next_number();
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
    set_hyperlink_actions(store, impl->enabled->GetSelection() == 0, impl->link_rules);
  }
  return true;
}

} // namespace elder_terms
