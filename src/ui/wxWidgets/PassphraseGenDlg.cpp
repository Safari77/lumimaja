/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */
// PassphraseGenDlg.cpp
//-----------------------------------------------------------------------------

#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include "PassphraseGenDlg.h"
#include "wxutils.h"

namespace {

enum {
  ID_PASSPHRASE_WORDLIST = 10449,
  ID_PASSPHRASE_WORDS = 10450,
  ID_PASSPHRASE_SEP,
  ID_PASSPHRASE_CAP,
  ID_PASSPHRASE_DIGIT,
  ID_PASSPHRASE_REGEN
};

constexpr PWSPassphrase::Wordlist kWordlists[] = {
  PWSPassphrase::Wordlist::EnglishEff,
  PWSPassphrase::Wordlist::German,
  PWSPassphrase::Wordlist::Latin,
};

constexpr wchar_t kSeparators[] = {L'-', L' ', L'.', L'_', L'\0'};

// Remember last-used generator options for the current session
PWSPassphrase::Options g_lastOptions{};

int WordlistToIndex(PWSPassphrase::Wordlist list) noexcept
{
  for (size_t i = 0; i < sizeof(kWordlists) / sizeof(kWordlists[0]); ++i) {
    if (kWordlists[i] == list) {
      return static_cast<int>(i);
    }
  }
  return 0;
}

int SeparatorToIndex(wchar_t sep) noexcept
{
  for (size_t i = 0; i < sizeof(kSeparators) / sizeof(kSeparators[0]); ++i) {
    if (kSeparators[i] == sep) {
      return static_cast<int>(i);
    }
  }
  return 0;
}

} // namespace

PassphraseGenDlg::PassphraseGenDlg(wxWindow *parent)
  : wxDialog(parent, wxID_ANY, _("Generate Passphrase"),
             wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
  wxBoxSizer *topSizer = new wxBoxSizer(wxVERTICAL);

  m_previewCtrl = new wxTextCtrl(
      this, wxID_ANY, wxEmptyString, wxDefaultPosition,
      wxSize(ConvertDialogToPixels(wxSize(250, -1)).x, -1),
      wxTE_READONLY);
  const wxFont monoFont = GetNotesMonoFont(m_previewCtrl->GetFont());
  if (monoFont.IsOk()) {
    m_previewCtrl->SetFont(monoFont);
  }
  topSizer->Add(m_previewCtrl, 0, wxEXPAND | wxALL, 8);

  m_entropyLabel = new wxStaticText(this, wxID_ANY, wxEmptyString);
  topSizer->Add(m_entropyLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

  wxFlexGridSizer *grid = new wxFlexGridSizer(3, 2, 6, 10);
  grid->AddGrowableCol(1, 1);

  grid->Add(new wxStaticText(this, wxID_ANY, _("Wordlist:")),
            0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
  wxArrayString listLabels;
  listLabels.Add(wxString::Format(_("English EFF (%zu words)"),
                                  PWSPassphrase::WordlistSize(PWSPassphrase::Wordlist::EnglishEff)));
  listLabels.Add(wxString::Format(_("German (%zu words)"),
                                  PWSPassphrase::WordlistSize(PWSPassphrase::Wordlist::German)));
  listLabels.Add(wxString::Format(_("Latin Diceware (%zu words)"),
                                  PWSPassphrase::WordlistSize(PWSPassphrase::Wordlist::Latin)));
  m_wordlistChoice = new wxChoice(this, ID_PASSPHRASE_WORDLIST, wxDefaultPosition,
                                  wxDefaultSize, listLabels);
  m_wordlistChoice->SetSelection(WordlistToIndex(g_lastOptions.wordlist));
  grid->Add(m_wordlistChoice, 1, wxEXPAND);

  grid->Add(new wxStaticText(this, wxID_ANY, _("Words:")),
            0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
  m_wordCountSpin = new wxSpinCtrl(
      this, ID_PASSPHRASE_WORDS,
      wxString::Format(wxT("%zu"), g_lastOptions.wordCount),
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS,
      static_cast<int>(PWSPassphrase::MIN_WORDS),
      static_cast<int>(PWSPassphrase::MAX_WORDS),
      static_cast<int>(g_lastOptions.wordCount));
  grid->Add(m_wordCountSpin, 0, wxEXPAND);

  grid->Add(new wxStaticText(this, wxID_ANY, _("Separator:")),
            0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
  wxArrayString sepLabels;
  sepLabels.Add(_("Hyphen (-)"));
  sepLabels.Add(_("Space ( )"));
  sepLabels.Add(_("Dot (.)"));
  sepLabels.Add(_("Underscore (_)"));
  sepLabels.Add(_("None"));
  m_separatorChoice = new wxChoice(this, ID_PASSPHRASE_SEP, wxDefaultPosition,
                                   wxDefaultSize, sepLabels);
  m_separatorChoice->SetSelection(SeparatorToIndex(g_lastOptions.separator));
  grid->Add(m_separatorChoice, 1, wxEXPAND);

  topSizer->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

  m_capitalizeCB = new wxCheckBox(this, ID_PASSPHRASE_CAP, _("Capitalize words"));
  m_capitalizeCB->SetValue(g_lastOptions.capitalize);
  topSizer->Add(m_capitalizeCB, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);

  m_appendDigitCB = new wxCheckBox(this, ID_PASSPHRASE_DIGIT, _("Append random digit (0-9)"));
  m_appendDigitCB->SetValue(g_lastOptions.appendDigit);
  topSizer->Add(m_appendDigitCB, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

  wxBoxSizer *btnRow = new wxBoxSizer(wxHORIZONTAL);
  wxButton *regenBtn = new wxButton(this, ID_PASSPHRASE_REGEN, _("&Regenerate"));
  btnRow->Add(regenBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
  btnRow->AddStretchSpacer(1);
  wxButton *okBtn = new wxButton(this, wxID_OK, _("&Use Passphrase"));
  okBtn->SetDefault();
  btnRow->Add(okBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  btnRow->Add(new wxButton(this, wxID_CANCEL, _("&Cancel")), 0, wxALIGN_CENTER_VERTICAL);
  topSizer->Add(btnRow, 0, wxEXPAND | wxALL, 8);

  Bind(wxEVT_CHOICE, &PassphraseGenDlg::OnOptionChanged, this, ID_PASSPHRASE_WORDLIST);
  Bind(wxEVT_SPINCTRL, &PassphraseGenDlg::OnWordCountChanged, this, ID_PASSPHRASE_WORDS);
  Bind(wxEVT_CHOICE, &PassphraseGenDlg::OnOptionChanged, this, ID_PASSPHRASE_SEP);
  Bind(wxEVT_CHECKBOX, &PassphraseGenDlg::OnOptionChanged, this, ID_PASSPHRASE_CAP);
  Bind(wxEVT_CHECKBOX, &PassphraseGenDlg::OnOptionChanged, this, ID_PASSPHRASE_DIGIT);
  Bind(wxEVT_BUTTON, &PassphraseGenDlg::OnRegenerate, this, ID_PASSPHRASE_REGEN);

  SetSizerAndFit(topSizer);
  CentreOnParent();
  Regenerate();
}

PWSPassphrase::Options PassphraseGenDlg::CurrentOptions() const
{
  PWSPassphrase::Options opts;
  const int listSel = m_wordlistChoice->GetSelection();
  if (listSel >= 0 && listSel < static_cast<int>(sizeof(kWordlists) / sizeof(kWordlists[0]))) {
    opts.wordlist = kWordlists[listSel];
  }
  opts.wordCount = static_cast<size_t>(m_wordCountSpin->GetValue());
  const int sepSel = m_separatorChoice->GetSelection();
  if (sepSel >= 0 && sepSel < static_cast<int>(sizeof(kSeparators) / sizeof(kSeparators[0]))) {
    opts.separator = kSeparators[sepSel];
  }
  opts.capitalize = m_capitalizeCB->GetValue();
  opts.appendDigit = m_appendDigitCB->GetValue();
  return opts;
}

void PassphraseGenDlg::Regenerate()
{
  const PWSPassphrase::Options opts = CurrentOptions();
  g_lastOptions = opts;
  m_passphrase = PWSPassphrase::Generate(opts);
  m_previewCtrl->ChangeValue(towxstring(m_passphrase));
  const double bits = PWSPassphrase::EstimateEntropyBits(opts);
  m_entropyLabel->SetLabel(wxString::Format(
      _("Estimated entropy: %.1f bits (%ls, %zu words)"),
      bits,
      PWSPassphrase::WordlistDisplayName(opts.wordlist),
      PWSPassphrase::WordlistSize(opts.wordlist)));
}

void PassphraseGenDlg::OnOptionChanged(wxCommandEvent & /*evt*/)
{
  Regenerate();
}

void PassphraseGenDlg::OnWordCountChanged(wxSpinEvent & /*evt*/)
{
  Regenerate();
}

void PassphraseGenDlg::OnRegenerate(wxCommandEvent & /*evt*/)
{
  Regenerate();
}
