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

#include "HelpDialog.h"
#include "IconProvider.h"
#include "core/PWSprefs.h"
#include "passwordsafeframe.h"
#include "PwsToolbarButtons.h"
#include "ThemeManager.h"
#include "pwsafeapp.h"
#include "version.h"

#include <sodium.h>

#include <cstdio>
#include <string>
#include <vector>

#include <wx/dialog.h>
#include <wx/html/htmlwin.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/utils.h>
#include <wx/weakref.h>

namespace {

#include "help_content.inc"

wxString ColourToHex(const wxColour &c) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "#%02X%02X%02X",
                static_cast<unsigned>(c.Red()),
                static_cast<unsigned>(c.Green()),
                static_cast<unsigned>(c.Blue()));
  return wxString::FromAscii(buf);
}

wxString EscapeHtml(const wxString &in) {
  wxString out;
  out.reserve(in.size() + 16);
  for (const wxUniChar ch : in) {
    switch (ch.GetValue()) {
      case '&': out += wxT("&amp;"); break;
      case '<': out += wxT("&lt;"); break;
      case '>': out += wxT("&gt;"); break;
      case '"': out += wxT("&quot;"); break;
      default:  out += ch; break;
    }
  }
  return out;
}

wxString StripMnemonics(const wxString &label) {
  return wxMenuItem::GetLabelText(label);
}

void AppendMenuRows(wxString &html, const wxMenu *menu, const wxString &prefix,
                    const wxString &rowBgA, const wxString &rowBgB, size_t &rowIdx) {
  if (menu == nullptr) {
    return;
  }
  for (const wxMenuItem *item : menu->GetMenuItems()) {
    if (item == nullptr || item->IsSeparator()) {
      continue;
    }
    const wxString fullLabel = item->GetItemLabel();
    const wxString textPart = StripMnemonics(fullLabel.BeforeFirst(wxT('\t')));
    const wxString shortcutPart = fullLabel.AfterFirst(wxT('\t'));
    const wxString qualified = prefix.empty() ? textPart : (prefix + wxT(" → ") + textPart);

    if (item->IsSubMenu()) {
      AppendMenuRows(html, item->GetSubMenu(), qualified, rowBgA, rowBgB, rowIdx);
      continue;
    }

    const wxString &bg = (rowIdx % 2 == 0) ? rowBgA : rowBgB;
    ++rowIdx;
    html << wxT("<tr bgcolor=\"") << bg << wxT("\">")
         << wxT("<td valign=\"top\">") << EscapeHtml(qualified) << wxT("</td>")
         << wxT("<td valign=\"top\"><code>")
         << (shortcutPart.empty() ? wxString(wxT("—")) : EscapeHtml(shortcutPart))
         << wxT("</code></td></tr>\n");
  }
}

wxString BuildShortcutsHtml(const wxString &thBg, const wxString &rowBgA, const wxString &rowBgB) {
  wxString html;
  html << wxT("<p>")
       << _("Generated live from the active menu bar and toolbar, including any custom shortcuts configured under Options → Shortcuts.")
       << wxT("</p>\n");

  const auto *topFrame = dynamic_cast<wxFrame *>(wxGetApp().GetTopWindow());
  const wxMenuBar *menuBar = (topFrame != nullptr) ? topFrame->GetMenuBar() : nullptr;

  if (menuBar != nullptr && menuBar->GetMenuCount() > 0) {
    html << wxT("<h3>") << _("Menu Commands &amp; Keyboard Shortcuts") << wxT("</h3>\n")
         << wxT("<table width=\"100%\" border=\"0\" cellpadding=\"5\" cellspacing=\"1\">\n")
         << wxT("<tr bgcolor=\"") << thBg << wxT("\"><th align=\"left\">")
         << _("Command") << wxT("</th><th align=\"left\" width=\"28%\">")
         << _("Shortcut") << wxT("</th></tr>\n");

    size_t rowIdx = 0;
    for (size_t i = 0; i < menuBar->GetMenuCount(); ++i) {
      const wxString menuTitle = StripMnemonics(menuBar->GetMenuLabel(i));
      AppendMenuRows(html, menuBar->GetMenu(i), menuTitle, rowBgA, rowBgB, rowIdx);
    }
    html << wxT("</table>\n");
  } else {
    html << wxT("<p><i>")
         << _("Open a password database to inspect the live main window menu shortcuts.")
         << wxT("</i></p>\n");
  }

  html << wxT("<h3>") << _("Main Toolbar Actions") << wxT("</h3>\n")
       << wxT("<ul>\n");
  for (size_t i = 0; i < sizeof(PwsToolbarButtons) / sizeof(PwsToolbarButtons[0]); ++i) {
    if (PwsToolbarButtons[i].id == ID_SEPARATOR) {
      continue;
    }
    html << wxT("<li>") << EscapeHtml(wxGetTranslation(PwsToolbarButtons[i].tooltip))
         << wxT("</li>\n");
  }
  html << wxT("</ul>\n");

  return html;
}

wxString BuildCliAndBuildHtml(const wxString &thBg, const wxString &rowBgA, const wxString &rowBgB) {
  wxString html;
  html << wxT("<h3>") << _("Build &amp; Runtime Capabilities") << wxT("</h3>\n")
       << wxT("<table width=\"100%\" border=\"0\" cellpadding=\"5\" cellspacing=\"1\">\n")
       << wxT("<tr bgcolor=\"") << thBg << wxT("\"><th align=\"left\" width=\"35%\">")
       << _("Component") << wxT("</th><th align=\"left\">")
       << _("Status / Version") << wxT("</th></tr>\n");

  struct InfoRow {
    wxString key;
    wxString value;
  };
  const std::vector<InfoRow> rows = {
      {_("Application"), pwsafeAppName + wxT(" ") + pwsafeVersionString},
      {_("KDF &amp; Encryption"), _("Argon2id v1.3 (Argon2d/i/id) + libsodium ChaCha20-Poly1305-IETF")},
      {_("libsodium"), wxString::FromUTF8(sodium_version_string())},
      {_("wxWidgets"), wxVERSION_STRING},
#ifdef NO_YUBI
      {_("YubiKey Support"), _("Disabled at build time (-DNO_YUBI)")},
#else
      {_("YubiKey Support"), _("Enabled (ykpers-1 HMAC-SHA1 challenge-response)")},
#endif
#ifdef NO_QR
      {_("QR Code Support"), _("Disabled at build time (-DNO_QR)")},
#else
      {_("QR Code Support"), _("Enabled (libqrencode)")},
#endif
      {_("Active Theme"), ThemeManager::IsDarkMode() ? _("Dark") : _("Light")},
      {_("Icon Scale"), wxString::Format(wxT("%d%%"), IconProvider::GetIconScalePercent())},
  };

  for (size_t i = 0; i < rows.size(); ++i) {
    const wxString &bg = (i % 2 == 0) ? rowBgA : rowBgB;
    html << wxT("<tr bgcolor=\"") << bg << wxT("\">")
         << wxT("<td><b>") << rows[i].key << wxT("</b></td>")
         << wxT("<td>") << EscapeHtml(rows[i].value) << wxT("</td></tr>\n");
  }
  html << wxT("</table>\n");

  html << wxT("<h3>") << _("Command-Line Options") << wxT("</h3>\n")
       << wxT("<table width=\"100%\" border=\"0\" cellpadding=\"5\" cellspacing=\"1\">\n")
       << wxT("<tr bgcolor=\"") << thBg << wxT("\"><th align=\"left\" width=\"35%\">")
       << _("Option") << wxT("</th><th align=\"left\">")
       << _("Description") << wxT("</th></tr>\n");

  const auto cliOpts = PwsafeApp::GetCommandLineHelp();
  for (size_t i = 0; i < cliOpts.size(); ++i) {
    const wxString &bg = (i % 2 == 0) ? rowBgA : rowBgB;
    wxString flagStr;
    if (!cliOpts[i].shortOpt.empty()) {
      flagStr << wxT("-") << cliOpts[i].shortOpt;
    }
    if (!cliOpts[i].longOpt.empty()) {
      if (!flagStr.empty()) {
        flagStr << wxT(", ");
      }
      flagStr << wxT("--") << cliOpts[i].longOpt;
    }
    if (flagStr.empty()) {
      flagStr = wxT("[database]");
    }
    html << wxT("<tr bgcolor=\"") << bg << wxT("\">")
         << wxT("<td><code>") << EscapeHtml(flagStr) << wxT("</code></td>")
         << wxT("<td>") << EscapeHtml(cliOpts[i].description) << wxT("</td></tr>\n");
  }
  html << wxT("</table>\n");

  return html;
}

class LumimajaHtmlWindow final : public wxHtmlWindow {
public:
  LumimajaHtmlWindow(wxWindow *parent, wxWindowID id)
      : wxHtmlWindow(parent, id, wxDefaultPosition, wxDefaultSize,
                     wxHW_SCROLLBAR_AUTO | wxBORDER_THEME) {}

  void OnLinkClicked(const wxHtmlLinkInfo &link) override {
    const wxString href = link.GetHref();
    if (href.StartsWith(wxT("http://")) || href.StartsWith(wxT("https://"))) {
      wxLaunchDefaultBrowser(href);
      return;
    }
    wxHtmlWindow::OnLinkClicked(link);
  }
};

class LumimajaHelpDialog final : public wxDialog {
public:
  explicit LumimajaHelpDialog(wxWindow *parent)
      : wxDialog(parent, wxID_ANY, _("Lumimaja Help"), wxDefaultPosition,
                 wxSize(820, 560),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX) {
    SetIcons(wxGetApp().GetAppIcons());
    SetMinSize(wxSize(620, 420));

    auto *rootSizer = new wxBoxSizer(wxVERTICAL);

    m_splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                      wxSP_3D | wxSP_LIVE_UPDATE);
    m_splitter->SetMinimumPaneSize(kMinPanePx);
    m_splitter->SetSashGravity(0.0);

    m_sectionList = new wxListBox(m_splitter, wxID_ANY);
    for (const auto &sec : kHelpGuideSections) {
      m_sectionList->Append(wxString::FromUTF8(sec.title.data(), sec.title.size()));
    }
    m_sectionList->Append(_("Commands & Shortcuts"));
    m_sectionList->Append(_("CLI & Build Info"));

    m_htmlView = new LumimajaHtmlWindow(m_splitter, wxID_ANY);
    m_htmlView->SetBorders(14);
    const int basePt = std::max(9, GetFont().GetPointSize());
    m_htmlView->SetStandardFonts(basePt);

    const int initialSash = ComputeDefaultSashPos();
    m_splitter->SplitVertically(m_sectionList, m_htmlView, initialSash);

    rootSizer->Add(m_splitter, 1, wxEXPAND | wxALL, 8);

    auto *btnSizer = new wxStdDialogButtonSizer();
    auto *closeBtn = new wxButton(this, wxID_CLOSE, _("&Close"));
    btnSizer->AddButton(closeBtn);
    btnSizer->Realize();
    rootSizer->Add(btnSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    SetSizer(rootSizer);
    SetAffirmativeId(wxID_CLOSE);
    SetEscapeId(wxID_CLOSE);
    RestoreDialogGeometry(initialSash);
    CentreOnParent();

    m_sectionList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) {
      RenderSelection();
    });
    m_splitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED, [this](wxSplitterEvent &evt) {
      const int pos = evt.GetSashPosition();
      if (pos >= kMinPanePx) {
        m_savedSashPos = pos;
      }
      evt.Skip();
    });
    closeBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      SaveDialogSize();
      if (IsModal()) {
        EndModal(wxID_CLOSE);
      } else {
        Close();
      }
    });
    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
      if (!IsIconized() && !IsMaximized()) {
        m_savedSize = GetSize();
      }
      evt.Skip();
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &evt) {
      SaveDialogSize();
      if (IsModal()) {
        evt.Skip();
      } else {
        Destroy();
      }
    });
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent &evt) {
      RenderSelection();
      evt.Skip();
    });

    SelectSection(HelpDialog::Section::Overview);
  }

  ~LumimajaHelpDialog() override {
    SaveDialogSize();
  }

  void SelectSection(HelpDialog::Section section) {
    const int idx = static_cast<int>(section);
    if (m_sectionList != nullptr && idx >= 0 &&
        idx < static_cast<int>(m_sectionList->GetCount())) {
      m_sectionList->SetSelection(idx);
      RenderSelection();
    }
  }

private:
  void RenderSelection() {
    if (m_sectionList == nullptr || m_htmlView == nullptr) {
      return;
    }
    const int sel = m_sectionList->GetSelection();
    if (sel == wxNOT_FOUND) {
      return;
    }

    const bool dark = ThemeManager::IsDarkMode();
    const wxString bgHex = ColourToHex(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
    const wxString fgHex = ColourToHex(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT));
    const wxString linkHex = dark ? wxString(wxT("#60A5FA")) : wxString(wxT("#2563EB"));
    const wxString thBg = dark ? wxString(wxT("#334155")) : wxString(wxT("#E2E8F0"));
    const wxString rowBgA = dark ? wxString(wxT("#1E293B")) : wxString(wxT("#FFFFFF"));
    const wxString rowBgB = dark ? wxString(wxT("#273449")) : wxString(wxT("#F8FAFC"));

    const wxString title = m_sectionList->GetString(static_cast<unsigned int>(sel));
    wxString body;
    const auto guideCount = static_cast<int>(kHelpGuideSections.size());
    if (sel >= 0 && sel < guideCount) {
      const auto &sec = kHelpGuideSections[static_cast<size_t>(sel)];
      body = wxString::FromUTF8(sec.htmlBody.data(), sec.htmlBody.size());
    } else if (sel == guideCount) {
      body = BuildShortcutsHtml(thBg, rowBgA, rowBgB);
    } else {
      body = BuildCliAndBuildHtml(thBg, rowBgA, rowBgB);
    }

    wxString doc;
    doc << wxT("<html><body bgcolor=\"") << bgHex
        << wxT("\" text=\"") << fgHex
        << wxT("\" link=\"") << linkHex << wxT("\">\n")
        << wxT("<h2>") << EscapeHtml(title) << wxT("</h2>\n")
        << body
        << wxT("</body></html>\n");
    m_htmlView->SetPage(doc);
  }

  static constexpr int kMinPanePx = 140;

  int ComputeDefaultSashPos() const {
    int maxWidth = 220;
    if (m_sectionList != nullptr) {
      for (unsigned int i = 0; i < m_sectionList->GetCount(); ++i) {
        const wxSize ext = m_sectionList->GetTextExtent(m_sectionList->GetString(i));
        maxWidth = std::max(maxWidth, ext.GetWidth() + 36);
      }
    }
    return std::clamp(maxWidth, kMinPanePx, 360);
  }

  void RestoreDialogGeometry(int defaultSash) {
    PWSprefs *prefs = PWSprefs::GetInstance();
    const int savedW = static_cast<int>(prefs->GetPref(PWSprefs::HelpDlgWidth));
    const int savedH = static_cast<int>(prefs->GetPref(PWSprefs::HelpDlgHeight));
    if (savedW > 0 && savedH > 0) {
      const wxSize minSz = GetMinSize();
      const wxRect displayRect = wxGetClientDisplayRect();
      int w = std::max(savedW, minSz.GetWidth());
      int h = std::max(savedH, minSz.GetHeight());
      if (displayRect.GetWidth() > 0 && displayRect.GetHeight() > 0) {
        w = std::min(w, displayRect.GetWidth());
        h = std::min(h, displayRect.GetHeight());
      }
      SetSize(wxSize(w, h));
      m_savedSize = wxSize(w, h);
    }

    const int savedSash = static_cast<int>(prefs->GetPref(PWSprefs::HelpDlgSashPos));
    const int targetSash = (savedSash >= kMinPanePx) ? savedSash : defaultSash;
    const int maxSash = std::max(kMinPanePx, GetClientSize().GetWidth() - kMinPanePx - 16);
    const int clampedSash = std::clamp(targetSash, kMinPanePx, maxSash);
    if (m_splitter != nullptr) {
      m_splitter->SetSashPosition(clampedSash);
      m_savedSashPos = clampedSash;
    }
  }

  void SaveDialogSize() const {
    PWSprefs *prefs = PWSprefs::GetInstance();
    wxSize sz = m_savedSize;
    if (sz == wxDefaultSize && !IsIconized()) {
      sz = GetSize();
    }
    bool changed = false;
    if (sz.GetWidth() > 0 && sz.GetHeight() > 0) {
      prefs->SetPref(PWSprefs::HelpDlgWidth, static_cast<unsigned int>(sz.GetWidth()));
      prefs->SetPref(PWSprefs::HelpDlgHeight, static_cast<unsigned int>(sz.GetHeight()));
      changed = true;
    }
    int sashPos = m_savedSashPos;
    if (sashPos < kMinPanePx && m_splitter != nullptr && m_splitter->IsSplit()) {
      sashPos = m_splitter->GetSashPosition();
    }
    if (sashPos >= kMinPanePx) {
      prefs->SetPref(PWSprefs::HelpDlgSashPos, static_cast<unsigned int>(sashPos));
      changed = true;
    }
    if (changed) {
      prefs->SaveApplicationPreferences();
    }
  }

  wxSplitterWindow *m_splitter = nullptr;
  wxListBox *m_sectionList = nullptr;
  LumimajaHtmlWindow *m_htmlView = nullptr;
  wxSize m_savedSize = wxDefaultSize;
  int m_savedSashPos = 0;
};

wxWeakRef<LumimajaHelpDialog> g_modelessHelp;

} // namespace

namespace HelpDialog {

void Show(wxWindow *parent, Section section) {
  auto *parentDlg = dynamic_cast<wxDialog *>(parent);
  if (parentDlg != nullptr && parentDlg->IsModal()) {
    LumimajaHelpDialog dlg(parent);
    dlg.SelectSection(section);
    dlg.ShowModal();
    return;
  }

  if (g_modelessHelp == nullptr) {
    wxWindow *owner = (parent != nullptr) ? parent : wxGetApp().GetTopWindow();
    g_modelessHelp = new LumimajaHelpDialog(owner);
  }
  g_modelessHelp->SelectSection(section);
  g_modelessHelp->Show();
  g_modelessHelp->Raise();
}

} // namespace HelpDialog
