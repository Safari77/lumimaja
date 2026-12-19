/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "PinnedStripPanel.h"

#include <algorithm>
#include <cmath>
#include <sodium/utils.h>

#include <wx/button.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/statline.h>

#include "IconProvider.h"
#include "core/PWSprefs.h"
#include "core/TotpCore.h"
#include "passwordsafeframe.h"
#include "wxutils.h"

namespace {

constexpr int kPinnedTotpTimerId = 10910;
constexpr int kMaxVisibleRows = 4;

IconProvider::IconId GetEntryIconId(const CItemData &item)
{
  if (item.IsNote()) {
    return IconProvider::IconId::TreeNote;
  }
  switch (item.GetEntryType()) {
    case CItemData::ET_ALIAS:        return IconProvider::IconId::TreeAlias;
    case CItemData::ET_ALIASBASE:    return IconProvider::IconId::TreeAliasBase;
    case CItemData::ET_SHORTCUT:     return IconProvider::IconId::TreeShortcut;
    case CItemData::ET_SHORTCUTBASE: return IconProvider::IconId::TreeShortcutBase;
    case CItemData::ET_NORMAL:
    default:                         return IconProvider::IconId::TreeEntry;
  }
}

wxString FormatTotpDisplay(const CItemData &item, bool masked)
{
  StringX code;
  time_t now = 0;
  double ratioExpired = 0.0;
  const PWSTotp::TOTP_Result rc =
      PWSTotp::GetNextTotpAuthCodeString(item, code, &now, &ratioExpired);
  if (rc != PWSTotp::Success) {
    return _("[TOTP error]");
  }

  const int remaining = std::clamp(
      static_cast<int>(std::ceil((1.0 - ratioExpired) *
                                 static_cast<double>(PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS))),
      1, static_cast<int>(PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS));

  wxString display;
  if (masked) {
    display = wxString::Format(wxT("\u2022\u2022\u2022 \u2022\u2022\u2022 (%2ds)"), remaining);
  } else {
    wxString wxCode = towxstring(code);
    if (wxCode.length() == 6) {
      wxCode.insert(3, wxT(' '));
    }
    display = wxString::Format(wxT("%ls (%2ds)"), wxCode.wc_str(), remaining);
  }

  if (!code.empty()) {
    sodium_memzero(&code[0], code.size() * sizeof(StringX::value_type));
    code.clear();
  }
  return display;
}

} // namespace

PinnedStripPanel::PinnedStripPanel(wxWindow *parent, PasswordSafeFrame *frame, PWScore &core)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL),
      m_frame(frame),
      m_core(core),
      m_totpTimer(this, kPinnedTotpTimerId)
{
  wxBoxSizer *topSizer = new wxBoxSizer(wxVERTICAL);

  wxBoxSizer *headerSizer = new wxBoxSizer(wxHORIZONTAL);
  m_headerIcon = new wxStaticBitmap(
      this, wxID_ANY, IconProvider::GetIcon(IconProvider::IconId::TreePinned, IconProvider::kMenuIconPx));
  headerSizer->Add(m_headerIcon, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);

  m_headerLabel = new wxStaticText(this, wxID_ANY, _("Pinned"));
  wxFont boldFont = m_headerLabel->GetFont();
  boldFont.MakeBold();
  m_headerLabel->SetFont(boldFont);
  headerSizer->Add(m_headerLabel, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

  m_toggleBtn = new wxButton(this, wxID_ANY, _("Hide"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
  m_toggleBtn->SetToolTip(_("Collapse or expand the Pinned quick-access strip"));
  m_toggleBtn->Bind(wxEVT_BUTTON, &PinnedStripPanel::OnToggleCollapse, this);
  headerSizer->Add(m_toggleBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

  topSizer->Add(headerSizer, 0, wxEXPAND | wxTOP | wxBOTTOM, 3);

  m_rowsContainer = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
  m_rowsContainer->SetScrollRate(0, 12);
  m_rowsSizer = new wxBoxSizer(wxVERTICAL);
  m_rowsContainer->SetSizer(m_rowsSizer);
  topSizer->Add(m_rowsContainer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

  topSizer->Add(new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLI_HORIZONTAL),
                0, wxEXPAND);

  SetSizer(topSizer);
  ApplyThemeColours();

  Bind(wxEVT_TIMER, &PinnedStripPanel::OnTotpTimer, this, kPinnedTotpTimerId);

  Hide();
}

PinnedStripPanel::~PinnedStripPanel()
{
  m_totpTimer.Stop();
}

void PinnedStripPanel::ApplyThemeColours()
{
  const wxColour bg = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
  const wxColour fg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
  SetBackgroundColour(bg);
  SetForegroundColour(fg);
  if (m_rowsContainer != nullptr) {
    m_rowsContainer->SetBackgroundColour(bg);
    m_rowsContainer->SetForegroundColour(fg);
  }
}

void PinnedStripPanel::ClearAndHide()
{
  m_totpTimer.Stop();
  for (TotpRow &row : m_totpRows) {
    if (row.codeLabel != nullptr) {
      row.codeLabel->SetLabel(wxEmptyString);
    }
  }
  m_totpRows.clear();

  if (m_rowsContainer != nullptr) {
    m_rowsContainer->Freeze();
    m_rowsSizer->Clear(true);
    m_rowsContainer->Thaw();
  }

  if (IsShown()) {
    Hide();
    if (GetParent() != nullptr) {
      GetParent()->Layout();
    }
  }
}

void PinnedStripPanel::RefreshThemeAndIcons()
{
  ApplyThemeColours();
  if (m_headerIcon != nullptr) {
    m_headerIcon->SetBitmap(
        IconProvider::GetIcon(IconProvider::IconId::TreePinned, IconProvider::kMenuIconPx));
  }
  if (IsShown()) {
    Rebuild();
  }
}

void PinnedStripPanel::Rebuild()
{
  std::vector<const CItemData *> pinned;
  for (ItemListConstIter iter = m_core.GetEntryIter();
       iter != m_core.GetEntryEndIter(); ++iter) {
    if (iter->second.IsPinned()) {
      pinned.push_back(&iter->second);
    }
  }

  if (pinned.empty()) {
    ClearAndHide();
    return;
  }

  std::sort(pinned.begin(), pinned.end(),
            [](const CItemData *a, const CItemData *b) {
              const wxString ta = towxstring(a->GetTitle());
              const wxString tb = towxstring(b->GetTitle());
              const int cmp = ta.CmpNoCase(tb);
              if (cmp != 0) {
                return cmp < 0;
              }
              return towxstring(a->GetGroup()).CmpNoCase(towxstring(b->GetGroup())) < 0;
            });

  m_headerLabel->SetLabel(wxString::Format(_("Pinned (%zu)"), pinned.size()));
  m_toggleBtn->SetLabel(m_collapsed ? _("Show") : _("Hide"));

  m_totpTimer.Stop();
  m_totpRows.clear();

  m_rowsContainer->Freeze();
  m_rowsSizer->Clear(true);

  const wxFont monoFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE).Bold());
  const bool readOnly = m_core.IsReadOnly();
  const bool masked = PWSprefs::GetInstance()->GetPref(PWSprefs::MaskPinnedTotp);

  int singleRowHeight = 32;
  for (const CItemData *item : pinned) {
    uuid_array_t rawUuid;
    item->GetUUID(rawUuid);
    const pws_os::CUUID cuuid(rawUuid);

    const CItemData *effective = item;
    if ((item->IsShortcut() || item->IsAlias()) && item->IsTwoFactorKeyEmpty()) {
      const CItemData *base = m_core.GetBaseEntry(item);
      if (base != nullptr) {
        effective = base;
      }
    }
    const bool hasTotp = !effective->IsNote() && !effective->IsTwoFactorKeyEmpty();

    wxPanel *rowPanel = new wxPanel(m_rowsContainer, wxID_ANY);
    rowPanel->SetBackgroundColour(m_rowsContainer->GetBackgroundColour());
    wxBoxSizer *rowSizer = new wxBoxSizer(wxHORIZONTAL);

    wxStaticBitmap *iconBmp = new wxStaticBitmap(
        rowPanel, wxID_ANY,
        IconProvider::GetIcon(GetEntryIconId(*item), IconProvider::kMenuIconPx));
    rowSizer->Add(iconBmp, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 4);

    wxString labelText = towxstring(item->GetTitle());
    if (!item->IsNote() && !item->IsUserEmpty()) {
      labelText << wxT(" [") << towxstring(item->GetUser()) << wxT("]");
    }
    wxStaticText *titleLbl = new wxStaticText(
        rowPanel, wxID_ANY, labelText, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
    wxString tip = towxstring(item->GetTitle());
    if (!item->IsGroupEmpty()) {
      tip.Prepend(towxstring(item->GetGroup()) + wxT(" / "));
    }
    titleLbl->SetToolTip(tip);
    rowSizer->Add(titleLbl, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);

    if (hasTotp) {
      const wxString initialTotp =
          m_collapsed ? wxString() : FormatTotpDisplay(*effective, masked);
      wxStaticText *totpLbl = new wxStaticText(rowPanel, wxID_ANY, initialTotp);
      totpLbl->SetFont(monoFont);
      rowSizer->Add(totpLbl, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
      m_totpRows.push_back(TotpRow{cuuid, totpLbl});

      wxButton *copyTotpBtn = new wxButton(
          rowPanel, wxID_ANY, _("Copy TOTP"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      copyTotpBtn->SetToolTip(_("Copy current TOTP code to clipboard"));
      copyTotpBtn->Bind(wxEVT_BUTTON, [this, cuuid](wxCommandEvent &) {
        ItemListIter pos = m_core.Find(cuuid);
        if (pos == m_core.GetEntryEndIter()) {
          return;
        }
        CItemData *target = &pos->second;
        if (target->IsTwoFactorKeyEmpty() && (target->IsShortcut() || target->IsAlias())) {
          CItemData *base = m_core.GetBaseEntry(target);
          if (base != nullptr) {
            target = base;
          }
        }
        if (m_frame != nullptr) {
          m_frame->DoCopyTotp(*target);
        }
      });
      rowSizer->Add(copyTotpBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    }

    if (item->IsNote()) {
      wxButton *openBtn = new wxButton(
          rowPanel, wxID_ANY, _("Open Note"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      openBtn->Bind(wxEVT_BUTTON, [this, cuuid](wxCommandEvent &) {
        CallAfter([this, cuuid]() {
          if (m_frame == nullptr) {
            return;
          }
          ItemListIter pos = m_core.Find(cuuid);
          if (pos != m_core.GetEntryEndIter()) {
            m_frame->DoEdit(pos->second);
          }
        });
      });
      rowSizer->Add(openBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

      if (!item->IsNotesEmpty()) {
        wxButton *copyNotesBtn = new wxButton(
            rowPanel, wxID_ANY, _("Copy Notes"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        copyNotesBtn->Bind(wxEVT_BUTTON, [this, cuuid](wxCommandEvent &) {
          if (m_frame == nullptr) {
            return;
          }
          ItemListIter pos = m_core.Find(cuuid);
          if (pos != m_core.GetEntryEndIter()) {
            m_frame->DoCopyNotes(pos->second);
          }
        });
        rowSizer->Add(copyNotesBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
      }
    } else {
      wxButton *copyPwBtn = new wxButton(
          rowPanel, wxID_ANY, _("Copy PW"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      copyPwBtn->SetToolTip(_("Copy Password to clipboard"));
      copyPwBtn->Bind(wxEVT_BUTTON, [this, cuuid](wxCommandEvent &) {
        if (m_frame == nullptr) {
          return;
        }
        ItemListIter pos = m_core.Find(cuuid);
        if (pos != m_core.GetEntryEndIter()) {
          CItemData *target = &pos->second;
          if (target->IsShortcut() || target->IsAlias()) {
            CItemData *base = m_core.GetBaseEntry(target);
            if (base != nullptr) {
              target = base;
            }
          }
          m_frame->DoCopyPassword(*target);
        }
      });
      rowSizer->Add(copyPwBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

      if (!item->IsUserEmpty()) {
        wxButton *copyUserBtn = new wxButton(
            rowPanel, wxID_ANY, _("Copy User"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        copyUserBtn->SetToolTip(_("Copy Username to clipboard"));
        copyUserBtn->Bind(wxEVT_BUTTON, [this, cuuid](wxCommandEvent &) {
          if (m_frame == nullptr) {
            return;
          }
          ItemListIter pos = m_core.Find(cuuid);
          if (pos != m_core.GetEntryEndIter()) {
            m_frame->DoCopyUsername(pos->second);
          }
        });
        rowSizer->Add(copyUserBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
      }
    }

    if (!readOnly) {
      wxButton *unpinBtn = new wxButton(
          rowPanel, wxID_ANY, wxT("\u00d7"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      unpinBtn->SetToolTip(_("Unpin entry"));
      unpinBtn->Bind(wxEVT_BUTTON, [this, cuuid](wxCommandEvent &) {
        CallAfter([this, cuuid]() {
          if (m_frame != nullptr) {
            m_frame->SetEntryPinned(cuuid, false);
          }
        });
      });
      rowSizer->Add(unpinBtn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2);
    }

    rowPanel->SetSizer(rowSizer);
    rowPanel->Layout();
    singleRowHeight = std::max(singleRowHeight, rowPanel->GetBestSize().y + 4);
    m_rowsSizer->Add(rowPanel, 0, wxEXPAND | wxTOP | wxBOTTOM, 1);
  }

  m_rowsContainer->FitInside();
  const int visibleRows = std::min(static_cast<int>(pinned.size()), kMaxVisibleRows);
  m_rowsContainer->SetMinSize(wxSize(-1, visibleRows * singleRowHeight + 4));
  m_rowsContainer->Show(!m_collapsed);
  m_rowsContainer->Thaw();

  Show();
  UpdateTotpCodes();
  UpdateTimerState();
  Layout();
  if (GetParent() != nullptr) {
    GetParent()->Layout();
  }
}

void PinnedStripPanel::UpdateTotpCodes()
{
  if (m_collapsed || m_totpRows.empty()) {
    return;
  }

  const bool masked = PWSprefs::GetInstance()->GetPref(PWSprefs::MaskPinnedTotp);
  for (TotpRow &row : m_totpRows) {
    if (row.codeLabel == nullptr) {
      continue;
    }
    ItemListConstIter pos = m_core.Find(row.uuid);
    if (pos == m_core.GetEntryEndIter()) {
      row.codeLabel->SetLabel(wxEmptyString);
      continue;
    }
    const CItemData *target = &pos->second;
    if (target->IsTwoFactorKeyEmpty() && (target->IsShortcut() || target->IsAlias())) {
      const CItemData *base = m_core.GetBaseEntry(target);
      if (base != nullptr) {
        target = base;
      }
    }
    if (target->IsNote() || target->IsTwoFactorKeyEmpty()) {
      row.codeLabel->SetLabel(wxEmptyString);
      continue;
    }
    const wxString nextLabel = FormatTotpDisplay(*target, masked);
    if (row.codeLabel->GetLabel() != nextLabel) {
      const wxSize oldBest = row.codeLabel->GetBestSize();
      row.codeLabel->SetLabel(nextLabel);
      if (row.codeLabel->GetBestSize() != oldBest && row.codeLabel->GetParent() != nullptr) {
        row.codeLabel->GetParent()->Layout();
      }
    }
  }
}

void PinnedStripPanel::UpdateTimerState()
{
  if (IsShown() && !m_collapsed && !m_totpRows.empty()) {
    if (!m_totpTimer.IsRunning()) {
      m_totpTimer.Start(500);
    }
  } else {
    m_totpTimer.Stop();
  }
}

void PinnedStripPanel::OnToggleCollapse(wxCommandEvent & /*evt*/)
{
  m_collapsed = !m_collapsed;
  m_toggleBtn->SetLabel(m_collapsed ? _("Show") : _("Hide"));
  if (m_collapsed) {
    for (TotpRow &row : m_totpRows) {
      if (row.codeLabel != nullptr) {
        row.codeLabel->SetLabel(wxEmptyString);
      }
    }
  }
  if (m_rowsContainer != nullptr) {
    m_rowsContainer->Show(!m_collapsed);
  }
  if (!m_collapsed) {
    UpdateTotpCodes();
  }
  UpdateTimerState();
  Layout();
  if (GetParent() != nullptr) {
    GetParent()->Layout();
  }
}

void PinnedStripPanel::OnTotpTimer(wxTimerEvent & /*evt*/)
{
  UpdateTotpCodes();
}
