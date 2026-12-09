/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file optionspropsheet.cpp
*
*/
// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

////@begin includes
#include "wx/bookctrl.h"
////@end includes

#include "wx/dirdlg.h"
#include "wx/fontdlg.h"
#include "wx/msgdlg.h"
#include "wx/debug.h"
#include <wx/taskbar.h>

#include "passwordsafeframe.h"
#include "optionspropsheet.h"
#include "core/PWSprefs.h"
#include "core/Util.h" // for datetime string
#include "core/PWSAuxParse.h" // for DEFAULT_AUTOTYPE
#include "./wxutils.h"
#include "./pwsmenushortcuts.h"
#include "pwsafeapp.h" // for set/get hashMemKiB / hashPasses
#include "../../core/PWSfileV3.h"
#include "core/Attachment.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include "pwsclip.h"
#include "ThemeManager.h"

#ifdef __WXMSW__
#include <wx/msw/msvcrt.h>
#endif

////@begin XPM images
////@end XPM images

/*!
 * COptions type definition
 */

IMPLEMENT_DYNAMIC_CLASS( COptions, wxPropertySheetDialog )


/*!
 * COptions event table definition
 */

BEGIN_EVENT_TABLE( COptions, wxPropertySheetDialog )
EVT_BUTTON( wxID_OK, COptions::OnOk )

////@begin COptions event table entries
  EVT_CHECKBOX( ID_CHECKBOX11, COptions::OnBackupB4SaveClick )
  EVT_RADIOBUTTON( ID_RADIOBUTTON4, COptions::OnBuPrefix )
  EVT_RADIOBUTTON( ID_RADIOBUTTON5, COptions::OnBuPrefix )
  EVT_COMBOBOX( ID_COMBOBOX2, COptions::OnSuffixCBSet )
  EVT_RADIOBUTTON( ID_RADIOBUTTON6, COptions::OnBuDirRB )
  EVT_RADIOBUTTON( ID_RADIOBUTTON7, COptions::OnBuDirRB )
  EVT_BUTTON( ID_BUTTON, COptions::OnBuDirBrowseClick )
  EVT_CHECKBOX( ID_CHECKBOX13, COptions::OnShowUsernameInTreeCB )
  EVT_CHECKBOX( ID_CHECKBOX19, COptions::OnPreExpiryWarnClick )
  EVT_BUTTON( ID_BTN_NOTES_FONT, COptions::OnSelectNotesFont )
  EVT_BUTTON( ID_BTN_NOTES_FONT_RESET, COptions::OnResetNotesFont )
  EVT_BUTTON( ID_BTN_NOTES_MONO_FONT, COptions::OnSelectNotesMonoFont )
  EVT_BUTTON( ID_BTN_NOTES_MONO_FONT_RESET, COptions::OnResetNotesMonoFont )
  EVT_CHECKBOX( ID_CHECKBOX_CLRCLP_TIMEOUT, COptions::OnClearClipboardTimeoutClick )
  EVT_CHECKBOX( ID_CHECKBOX24, COptions::OnUseDefaultUserClick )
  EVT_BUTTON( ID_BUTTON8, COptions::OnBrowseLocationClick )
  EVT_CHECKBOX( ID_CHECKBOX26, COptions::OnPWHistSaveClick )
  EVT_RADIOBUTTON( ID_PWHISTNOCHANGE, COptions::OnPWHistRB )
  EVT_RADIOBUTTON( ID_PWHISTSTOP, COptions::OnPWHistRB )
  EVT_RADIOBUTTON( ID_PWHISTSTART, COptions::OnPWHistRB )
  EVT_RADIOBUTTON( ID_PWHISTSETMAX, COptions::OnPWHistRB )
  EVT_BUTTON( ID_PWHISTNOCHANGE, COptions::OnPWHistApply )
  EVT_CHECKBOX( ID_CHECKBOX29, COptions::OnLockOnIdleClick )
  EVT_CHECKBOX( ID_CHECKBOX30, COptions::OnUseSystrayClick )
  EVT_SLIDER( ID_SLIDER_MEM, COptions::OnHashMemSlider )
  EVT_SPINCTRL( ID_SPINCTRL_MEM, COptions::OnHashMemSpin )
  EVT_TEXT( ID_SPINCTRL_MEM, COptions::OnHashMemText )
  EVT_SLIDER( ID_SLIDER, COptions::OnHashPassesSlider )
  EVT_SPINCTRL( ID_SPINCTRL_PASSES, COptions::OnHashPassesSpin )
  EVT_TEXT( ID_SPINCTRL_PASSES, COptions::OnHashPassesText )
////@end COptions event table entries

  EVT_BOOKCTRL_PAGE_CHANGING(wxID_ANY, COptions::OnPageChanging)
  EVT_BOOKCTRL_PAGE_CHANGING(wxID_ANY, COptions::OnPageChanging)
END_EVENT_TABLE()

const wxString BUSuffix[] = {
  L"None",
  L"YYYYMMMDD_HHMMSS",
  L"Incremented Number [001-999]",
};

enum {NO_SFX, TS_SFX, INC_SFX}; // For backup file suffix name

// Following in enum order (see PWSprefs.h)
const wxString DCAStrings[] = {
  L"Copy password to clipboard",
  L"Edit/View selected entry",
  L"Autotype",
  L"Browse to URL",
  L"Copy notes to clipboard",
  L"Copy username to clipboard",
  L"Copy password to clipboard, minimize",
  L"Browse to URL + Autotype",
  L"Run Command",
  L"Send email",
};

/*!
 * COptions constructors
 */

COptions::COptions()
{
  Init();
}

COptions::COptions( wxWindow* parent, wxWindowID id, const wxString& caption, const wxPoint& pos, const wxSize& size, long style )
{
  Init();
  Create(parent, id, caption, pos, size, style);
}


/*!
 * COptions creator
 */

bool COptions::Create( wxWindow* parent, wxWindowID id, const wxString& caption, const wxPoint& pos, const wxSize& size, long style )
{
////@begin COptions creation
  SetExtraStyle(wxWS_EX_VALIDATE_RECURSIVELY|wxWS_EX_BLOCK_EVENTS);
  wxPropertySheetDialog::Create( parent, id, caption, pos, size, style );

  CreateButtons(wxOK|wxCANCEL|wxHELP);
  CreateControls();
  LayoutDialog();
  Centre();
////@end COptions creation
  PrefsToPropSheet();
  wxCommandEvent dummyEv;
  OnSuffixCBSet(dummyEv);
  OnBuDirRB(dummyEv);
  OnPWHistSaveClick(dummyEv);
  m_pwhistapplyBN->Enable(false);
  OnLockOnIdleClick(dummyEv);
  OnUseSystrayClick(dummyEv);
  return true;
}


/*!
 * COptions destructor
 */

COptions::~COptions()
{
////@begin COptions destruction
////@end COptions destruction
}


/*!
 * Member initialisation
 */

void COptions::Init()
{
////@begin COptions member initialisation
  m_dfltbuprefixRB = NULL;
  m_usrbuprefixRB = NULL;
  m_usrbuprefixTxt = NULL;
  m_busuffixCB = NULL;
  m_bumaxinc = NULL;
  m_suffixExample = NULL;
  m_dfltbudirRB = NULL;
  m_usrbudirRB = NULL;
  m_usrbudirTxt = NULL;
  m_buDirBN = NULL;
  m_showpasswordintreeCB = NULL;
  m_maskPinnedTotpCB = nullptr;
  m_preexpirywarnCB = NULL;
  m_preexpirywarndaysSB = NULL;
  m_notesNormalFontLBL = NULL;
  m_notesMonoFontLBL = NULL;
  m_notesNormalFontResetBN = NULL;
  m_notesMonoFontResetBN = NULL;
  m_appearanceSystemRB = nullptr;
  m_appearanceLightRB = nullptr;
  m_appearanceDarkRB = nullptr;
  m_iconScaleCH = nullptr;
  m_DCACB = NULL;
  m_SDCACB = NULL;
  m_defusernameTXT = NULL;
  m_defusernameLBL = NULL;
  m_pwhistsaveCB = NULL;
  m_pwhistnumdfltSB = NULL;
  m_pwhistapplyBN = NULL;
  m_seclockonidleCB = NULL;
  m_secidletimeoutSB = NULL;
  m_secclrclpafterCB = NULL;
  m_secclrclpsecsSB = NULL;
  m_hashMemSlider = NULL;
  m_hashMemMiBSB = NULL;
  m_hashPassesSliderCtrl = NULL;
  m_hashPassesSB = NULL;
  m_attMaxSizeMiBSB = nullptr;
  m_attRecordSha256CB = nullptr;
  m_attRecordBlake2bCB = nullptr;
  m_attRecordBlake3CB = nullptr;
  m_sysusesystrayCB = NULL;
  m_systrayclosediconcolourRB = NULL;
  m_sysmaxREitemsSB = NULL;
  m_systrayWarning = NULL;
  m_hashPassesSlider = DEFAULT_HASH_PASSES;
  m_hashMemKiBSlider = 0;
  m_maxHashMemMiB = MAX_HASH_MEM_KIB / 1024;
  m_origHashMemKiB = DEFAULT_HASH_MEM_KIB;
  m_origHashPasses = DEFAULT_HASH_PASSES;
  m_hashMemModified = false;
  m_hashPassesModified = false;
  m_syncingArgon2Controls = false;
////@end COptions member initialisation
}


/*!
 * Control creation for COptions
 */

void COptions::CreateControls()
{
////@begin COptions content construction
  wxPanel* itemPanel2 = new wxPanel( GetBookCtrl(), ID_PANEL, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer3 = new wxBoxSizer(wxVERTICAL);
  itemPanel2->SetSizer(itemBoxSizer3);

  wxCheckBox* itemCheckBox4 = new wxCheckBox( itemPanel2, ID_CHECKBOX10, _("Save database immediately after Edit or Add"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox4->SetValue(false);
  itemBoxSizer3->Add(itemCheckBox4, 0, wxALIGN_LEFT|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer5Static = new wxStaticBox(itemPanel2, wxID_ANY, _("Intermediate Backups"));
  wxStaticBoxSizer* itemStaticBoxSizer5 = new wxStaticBoxSizer(itemStaticBoxSizer5Static, wxVERTICAL);
  itemBoxSizer3->Add(itemStaticBoxSizer5, 0, wxGROW|wxALL, 5);
  wxCheckBox* itemCheckBox6 = new wxCheckBox( itemPanel2, ID_CHECKBOX11, _("Create intermediate backups (.ibak) before saving"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox6->SetValue(false);
  itemStaticBoxSizer5->Add(itemCheckBox6, 0, wxALIGN_LEFT|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer7Static = new wxStaticBox(itemPanel2, wxID_ANY, _("Backup Name"));
  wxStaticBoxSizer* itemStaticBoxSizer7 = new wxStaticBoxSizer(itemStaticBoxSizer7Static, wxVERTICAL);
  itemStaticBoxSizer5->Add(itemStaticBoxSizer7, 0, wxGROW|wxALL, 5);
  wxStaticText* itemStaticText8 = new wxStaticText( itemPanel2, wxID_STATIC, _("Base:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStaticBoxSizer7->Add(itemStaticText8, 0, wxALIGN_LEFT|wxALL, 5);

  m_dfltbuprefixRB = new wxRadioButton( itemPanel2, ID_RADIOBUTTON4, _("Database name"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP );
  m_dfltbuprefixRB->SetValue(false);
  itemStaticBoxSizer7->Add(m_dfltbuprefixRB, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer10 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer7->Add(itemBoxSizer10, 0, wxGROW|wxALL, 0);
  m_usrbuprefixRB = new wxRadioButton( itemPanel2, ID_RADIOBUTTON5, _("Other:"), wxDefaultPosition, wxDefaultSize, 0 );
  m_usrbuprefixRB->SetValue(false);
  itemBoxSizer10->Add(m_usrbuprefixRB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_usrbuprefixTxt = new wxTextCtrl( itemPanel2, ID_TEXTCTRL9, wxEmptyString, wxDefaultPosition, wxSize(itemPanel2->ConvertDialogToPixels(wxSize(90, -1)).x, -1), 0 );
  itemBoxSizer10->Add(m_usrbuprefixTxt, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticLine* itemStaticLine13 = new wxStaticLine( itemPanel2, wxID_STATIC, wxDefaultPosition, wxDefaultSize, wxLI_HORIZONTAL );
  itemStaticBoxSizer7->Add(itemStaticLine13, 0, wxGROW|wxALL, 5);

  wxStaticText* itemStaticText14 = new wxStaticText( itemPanel2, wxID_STATIC, _("Suffix:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStaticBoxSizer7->Add(itemStaticText14, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer15 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer7->Add(itemBoxSizer15, 0, wxGROW|wxALL, 0);
  wxArrayString m_busuffixCBStrings;
  for (int i = 0; i < int(sizeof(BUSuffix)/sizeof(BUSuffix[0])); ++i) {
    m_busuffixCBStrings.Add(_(BUSuffix[i]));
  }
  m_busuffixCB = new wxComboBox( itemPanel2, ID_COMBOBOX2, wxEmptyString, wxDefaultPosition, wxSize(itemPanel2->ConvertDialogToPixels(wxSize(140, -1)).x, -1), m_busuffixCBStrings, wxCB_READONLY );
  itemBoxSizer15->Add(m_busuffixCB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText17 = new wxStaticText( itemPanel2, wxID_STATIC, _("Max."), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer15->Add(itemStaticText17, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_bumaxinc = new wxSpinCtrl( itemPanel2, ID_SPINCTRL9, _T("0"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0 );
  itemBoxSizer15->Add(m_bumaxinc, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxBoxSizer* itemBoxSizer19 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer7->Add(itemBoxSizer19, 0, wxGROW|wxALL, 5);
  wxStaticText* itemStaticText20 = new wxStaticText( itemPanel2, wxID_STATIC, _("Example:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer19->Add(itemStaticText20, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_suffixExample = new wxStaticText( itemPanel2, wxID_STATIC, wxEmptyString, wxDefaultPosition, wxSize(itemPanel2->ConvertDialogToPixels(wxSize(160, -1)).x, -1), 0 );
  itemBoxSizer19->Add(m_suffixExample, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticLine* itemStaticLine22 = new wxStaticLine( itemPanel2, wxID_STATIC, wxDefaultPosition, wxDefaultSize, wxLI_HORIZONTAL );
  itemStaticBoxSizer5->Add(itemStaticLine22, 0, wxGROW|wxALL, 5);

  wxStaticText* itemStaticText23 = new wxStaticText( itemPanel2, wxID_STATIC, _("Backup directory:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStaticBoxSizer5->Add(itemStaticText23, 0, wxALIGN_LEFT|wxALL, 5);

  m_dfltbudirRB = new wxRadioButton( itemPanel2, ID_RADIOBUTTON6, _("Same as database's"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP );
  m_dfltbudirRB->SetValue(false);
  itemStaticBoxSizer5->Add(m_dfltbudirRB, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer25 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer5->Add(itemBoxSizer25, 0, wxGROW|wxALL, 0);
  m_usrbudirRB = new wxRadioButton( itemPanel2, ID_RADIOBUTTON7, _("Other:"), wxDefaultPosition, wxDefaultSize, 0 );
  m_usrbudirRB->SetValue(false);
  itemBoxSizer25->Add(m_usrbudirRB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_usrbudirTxt = new wxTextCtrl( itemPanel2, ID_TEXTCTRL10, wxEmptyString, wxDefaultPosition, wxSize(itemPanel2->ConvertDialogToPixels(wxSize(90, -1)).x, -1), 0 );
  itemBoxSizer25->Add(m_usrbudirTxt, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_buDirBN = new wxButton( itemPanel2, ID_BUTTON, _("Browse"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer25->Add(m_buDirBN, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);

  GetBookCtrl()->AddPage(itemPanel2, _("Backups"));

  wxPanel* itemPanel29 = new wxPanel( GetBookCtrl(), ID_PANEL1, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer30 = new wxBoxSizer(wxVERTICAL);
  itemPanel29->SetSizer(itemBoxSizer30);

  wxCheckBox* itemCheckBox31 = new wxCheckBox( itemPanel29, ID_CHECKBOX12, _("Always keep Lumimaja on top"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox31->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox31, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox32 = new wxCheckBox( itemPanel29, ID_CHECKBOX13, _("Show Username in Tree View"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox32->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox32, 0, wxALIGN_LEFT|wxALL, 5);

  m_showpasswordintreeCB = new wxCheckBox( itemPanel29, ID_CHECKBOX14, _("Show Password in Tree View"), wxDefaultPosition, wxDefaultSize, 0 );
  m_showpasswordintreeCB->SetValue(false);
  itemBoxSizer30->Add(m_showpasswordintreeCB, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox34 = new wxCheckBox( itemPanel29, ID_CHECKBOX15, _("Show Notes as ToolTips in Tree && List views"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox34->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox34, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox35 = new wxCheckBox( itemPanel29, ID_CHECKBOX16, _("Show Password in Add && Edit"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox35->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox35, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox36 = new wxCheckBox( itemPanel29, ID_CHECKBOX17, _("Show Notes in Edit"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox36->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox36, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox37 = new wxCheckBox( itemPanel29, ID_CHECKBOX18, _("Word Wrap Notes in Add && Edit"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox37->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox37, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox38 = new wxCheckBox( itemPanel29, ID_CHECKBOX38, _("Put Groups first in Tree View"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox38->SetValue(false);
  itemBoxSizer30->Add(itemCheckBox38, 0, wxALIGN_LEFT|wxALL, 5);

  m_maskPinnedTotpCB = new wxCheckBox( itemPanel29, ID_MASK_PINNED_TOTP, _("Mask live TOTP codes in Pinned strip"), wxDefaultPosition, wxDefaultSize, 0 );
  m_maskPinnedTotpCB->SetValue(false);
  itemBoxSizer30->Add(m_maskPinnedTotpCB, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer39 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer30->Add(itemBoxSizer39, 0, wxGROW|wxALL, 0);
  m_preexpirywarnCB = new wxCheckBox( itemPanel29, ID_CHECKBOX19, _("Warn"), wxDefaultPosition, wxDefaultSize, 0 );
  m_preexpirywarnCB->SetValue(false);
  itemBoxSizer39->Add(m_preexpirywarnCB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_preexpirywarndaysSB = new wxSpinCtrl( itemPanel29, ID_SPINCTRL10, _T("1"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 30, 1 );
  itemBoxSizer39->Add(m_preexpirywarndaysSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText42 = new wxStaticText( itemPanel29, wxID_STATIC, _("days before passwords expire"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer39->Add(itemStaticText42, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxArrayString itemRadioBox43Strings;
  itemRadioBox43Strings.Add(_("&Fully collapsed"));
  itemRadioBox43Strings.Add(_("&Fully expanded"));
  itemRadioBox43Strings.Add(_("&Same as when last saved"));
  wxRadioBox* itemRadioBox43 = new wxRadioBox( itemPanel29, ID_RADIOBOX, _("Initial Tree View"), wxDefaultPosition, wxDefaultSize, itemRadioBox43Strings, 1, wxRA_SPECIFY_COLS );
  itemRadioBox43->SetSelection(0);
  itemBoxSizer30->Add(itemRadioBox43, 0, wxGROW|wxALL, 5);

  wxStaticBox* appearanceBox = new wxStaticBox(itemPanel29, wxID_ANY, _("Appearance"));
  wxStaticBoxSizer* appearanceSizer = new wxStaticBoxSizer(appearanceBox, wxVERTICAL);
  itemBoxSizer30->Add(appearanceSizer, 0, wxGROW|wxALL, 5);

  wxFlexGridSizer* appearanceGrid = new wxFlexGridSizer(2, 2, 6, 10);
  appearanceGrid->AddGrowableCol(1, 1);
  appearanceSizer->Add(appearanceGrid, 0, wxGROW|wxALL, 5);

  appearanceGrid->Add(new wxStaticText(itemPanel29, wxID_STATIC, _("Theme:")),
                      0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
  wxBoxSizer* themeRow = new wxBoxSizer(wxHORIZONTAL);
  m_appearanceSystemRB = new wxRadioButton(itemPanel29, ID_APPEARANCE_MODE, _("Automatic (System)"),
                                           wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
  m_appearanceLightRB = new wxRadioButton(itemPanel29, wxID_ANY, _("Light"));
  m_appearanceDarkRB = new wxRadioButton(itemPanel29, wxID_ANY, _("Dark"));
  m_appearanceSystemRB->SetValue(true);
  themeRow->Add(m_appearanceSystemRB, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 12);
  themeRow->Add(m_appearanceLightRB, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 12);
  themeRow->Add(m_appearanceDarkRB, 0, wxALIGN_CENTER_VERTICAL, 0);
  appearanceGrid->Add(themeRow, 1, wxEXPAND|wxALIGN_CENTER_VERTICAL, 0);

  appearanceGrid->Add(new wxStaticText(itemPanel29, wxID_STATIC, _("Icon scale:")),
                      0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
  wxArrayString iconScaleStrings;
  iconScaleStrings.Add(_("75%"));
  iconScaleStrings.Add(_("100%"));
  iconScaleStrings.Add(_("125%"));
  iconScaleStrings.Add(_("150%"));
  iconScaleStrings.Add(_("175%"));
  iconScaleStrings.Add(_("200%"));
  iconScaleStrings.Add(_("250%"));
  iconScaleStrings.Add(_("300%"));
  m_iconScaleCH = new wxChoice(itemPanel29, ID_ICON_SCALE, wxDefaultPosition, wxDefaultSize,
                               iconScaleStrings);
  m_iconScaleCH->SetSelection(1); // 100%
  m_iconScaleCH->SetToolTip(_("Scale factor for toolbar, search bar, dragbar, tree, tray, and button icons"));
  appearanceGrid->Add(m_iconScaleCH, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);

  wxStaticBox* notesFontsBox = new wxStaticBox(itemPanel29, wxID_ANY, _("Notes Fonts"));
  wxStaticBoxSizer* notesFontsSizer = new wxStaticBoxSizer(notesFontsBox, wxVERTICAL);
  itemBoxSizer30->Add(notesFontsSizer, 0, wxGROW|wxALL, 5);

  wxFlexGridSizer* notesFontsGrid = new wxFlexGridSizer(2, 3, 4, 8);
  notesFontsGrid->AddGrowableCol(1, 1);
  notesFontsSizer->Add(notesFontsGrid, 0, wxGROW|wxALL, 5);

  notesFontsGrid->Add(new wxStaticText(itemPanel29, wxID_STATIC, _("Normal font:")),
                      0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
  m_notesNormalFontLBL = new wxStaticText(itemPanel29, wxID_STATIC, _("Default"),
                                          wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
  notesFontsGrid->Add(m_notesNormalFontLBL, 1, wxEXPAND|wxALIGN_CENTER_VERTICAL, 0);
  wxBoxSizer* normalFontBtns = new wxBoxSizer(wxHORIZONTAL);
  normalFontBtns->Add(new wxButton(itemPanel29, ID_BTN_NOTES_FONT, _("Select...")),
                      0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  m_notesNormalFontResetBN = new wxButton(itemPanel29, ID_BTN_NOTES_FONT_RESET, _("Reset"));
  normalFontBtns->Add(m_notesNormalFontResetBN, 0, wxALIGN_CENTER_VERTICAL, 0);
  notesFontsGrid->Add(normalFontBtns, 0, wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 0);

  notesFontsGrid->Add(new wxStaticText(itemPanel29, wxID_STATIC, _("Monospace font:")),
                      0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 0);
  m_notesMonoFontLBL = new wxStaticText(itemPanel29, wxID_STATIC, _("Default (Monospace)"),
                                        wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
  notesFontsGrid->Add(m_notesMonoFontLBL, 1, wxEXPAND|wxALIGN_CENTER_VERTICAL, 0);
  wxBoxSizer* monoFontBtns = new wxBoxSizer(wxHORIZONTAL);
  monoFontBtns->Add(new wxButton(itemPanel29, ID_BTN_NOTES_MONO_FONT, _("Select...")),
                    0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  m_notesMonoFontResetBN = new wxButton(itemPanel29, ID_BTN_NOTES_MONO_FONT_RESET, _("Reset"));
  monoFontBtns->Add(m_notesMonoFontResetBN, 0, wxALIGN_CENTER_VERTICAL, 0);
  notesFontsGrid->Add(monoFontBtns, 0, wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 0);

  GetBookCtrl()->AddPage(itemPanel29, _("Display"));

  wxPanel* itemPanel44 = new wxPanel( GetBookCtrl(), ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer45 = new wxBoxSizer(wxVERTICAL);
  itemPanel44->SetSizer(itemBoxSizer45);

  wxCheckBox* itemCheckBox46 = new wxCheckBox( itemPanel44, ID_CHECKBOX20, _("Confirm deletion of items"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox46->SetValue(false);
  itemBoxSizer45->Add(itemCheckBox46, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox47 = new wxCheckBox( itemPanel44, ID_CHECKBOX21, _("Record last access times"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox47->SetValue(false);
  itemBoxSizer45->Add(itemCheckBox47, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox48 = new wxCheckBox( itemPanel44, ID_CHECKBOX22, _("Escape key closes application"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox48->SetValue(false);
  itemBoxSizer45->Add(itemCheckBox48, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer49 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer45->Add(itemBoxSizer49, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText50 = new wxStaticText( itemPanel44, wxID_STATIC, _("Double-click action"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer49->Add(itemStaticText50, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  itemBoxSizer49->Add(20, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  // Prepare strings for DblClick & Shift+DblClick combos
  wxArrayString m_DCACBStrings;
  wxArrayString m_SDCACBStrings;
  for (int i = 0; i < int(sizeof(DCAStrings)/sizeof(DCAStrings[0])); ++i) {
    wxString tmp = _(DCAStrings[i]);
    m_DCACBStrings.Add(tmp);
    m_SDCACBStrings.Add(tmp);
  }

  // This is to avoid a nasty assert on OSX with wx3.0.2
  auto cbStyle = wxCB_READONLY;
#ifndef  __WXMAC__
  cbStyle |= wxCB_SORT;
#endif

  m_DCACB = new wxComboBox( itemPanel44, ID_COMBOBOX3, wxEmptyString, wxDefaultPosition, wxDefaultSize, m_DCACBStrings, cbStyle );
  itemBoxSizer49->Add(m_DCACB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxBoxSizer* itemBoxSizer53 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer45->Add(itemBoxSizer53, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText54 = new wxStaticText( itemPanel44, wxID_STATIC, _("Shift double-click action"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer53->Add(itemStaticText54, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_SDCACB = new wxComboBox( itemPanel44, ID_COMBOBOX, wxEmptyString, wxDefaultPosition, wxDefaultSize, m_SDCACBStrings, cbStyle );
  itemBoxSizer53->Add(m_SDCACB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer56Static = new wxStaticBox(itemPanel44, wxID_ANY, _("Autotype"));
  wxStaticBoxSizer* itemStaticBoxSizer56 = new wxStaticBoxSizer(itemStaticBoxSizer56Static, wxVERTICAL);
  itemBoxSizer45->Add(itemStaticBoxSizer56, 0, wxGROW|wxALL, 5);
  wxCheckBox* itemCheckBox57 = new wxCheckBox( itemPanel44, ID_CHECKBOX23, _("Minimize after Autotype"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox57->SetValue(false);
  itemStaticBoxSizer56->Add(itemCheckBox57, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer58 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer56->Add(itemBoxSizer58, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText59 = new wxStaticText( itemPanel44, wxID_STATIC, _("Default Autotype string:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer58->Add(itemStaticText59, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxTextCtrl* itemTextCtrl60 = new wxTextCtrl( itemPanel44, ID_TEXTCTRL11, wxEmptyString, wxDefaultPosition, wxSize(itemPanel44->ConvertDialogToPixels(wxSize(90, -1)).x, -1), 0 );
  itemBoxSizer58->Add(itemTextCtrl60, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer61Static = new wxStaticBox(itemPanel44, wxID_ANY, _("Default Username"));
  wxStaticBoxSizer* itemStaticBoxSizer61 = new wxStaticBoxSizer(itemStaticBoxSizer61Static, wxVERTICAL);
  itemBoxSizer45->Add(itemStaticBoxSizer61, 0, wxGROW|wxALL, 5);
  wxBoxSizer* itemBoxSizer62 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer61->Add(itemBoxSizer62, 0, wxGROW|wxALL, 0);
  wxCheckBox* itemCheckBox63 = new wxCheckBox( itemPanel44, ID_CHECKBOX24, _("Use"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox63->SetValue(false);
  itemBoxSizer62->Add(itemCheckBox63, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_defusernameTXT = new wxTextCtrl( itemPanel44, ID_TEXTCTRL12, wxEmptyString, wxDefaultPosition, wxSize(itemPanel44->ConvertDialogToPixels(wxSize(90, -1)).x, -1), 0 );
  itemBoxSizer62->Add(m_defusernameTXT, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_defusernameLBL = new wxStaticText( itemPanel44, wxID_STATIC, _("as default username"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer62->Add(m_defusernameLBL, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxCheckBox* itemCheckBox66 = new wxCheckBox( itemPanel44, ID_CHECKBOX25, _("Query user to set default username"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox66->SetValue(false);
  itemStaticBoxSizer61->Add(itemCheckBox66, 0, wxALIGN_LEFT|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer67Static = new wxStaticBox(itemPanel44, wxID_ANY, _("Alternate Browser"));
  wxStaticBoxSizer* itemStaticBoxSizer67 = new wxStaticBoxSizer(itemStaticBoxSizer67Static, wxVERTICAL);
  itemBoxSizer45->Add(itemStaticBoxSizer67, 0, wxGROW|wxALL, 5);
  wxBoxSizer* itemBoxSizer68 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer67->Add(itemBoxSizer68, 0, wxGROW|wxALL, 0);
  wxTextCtrl* itemTextCtrl69 = new wxTextCtrl( itemPanel44, ID_TEXTCTRL13, wxEmptyString, wxDefaultPosition, wxSize(itemPanel44->ConvertDialogToPixels(wxSize(120, -1)).x, -1), 0 );
  itemBoxSizer68->Add(itemTextCtrl69, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton70 = new wxButton( itemPanel44, ID_BUTTON8, _("Browse"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer68->Add(itemButton70, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxBoxSizer* itemBoxSizer71 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer67->Add(itemBoxSizer71, 0, wxGROW|wxALL, 0);
  wxTextCtrl* itemTextCtrl72 = new wxTextCtrl( itemPanel44, ID_TEXTCTRL14, wxEmptyString, wxDefaultPosition, wxSize(itemPanel44->ConvertDialogToPixels(wxSize(60, -1)).x, -1), 0 );
  itemBoxSizer71->Add(itemTextCtrl72, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText73 = new wxStaticText( itemPanel44, wxID_STATIC, _("Browser Command Line parameters"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer71->Add(itemStaticText73, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  GetBookCtrl()->AddPage(itemPanel44, _("Misc."));

  wxPanel* itemPanel74 = new wxPanel( GetBookCtrl(), ID_PANEL4, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer75 = new wxBoxSizer(wxVERTICAL);
  itemPanel74->SetSizer(itemBoxSizer75);

  wxBoxSizer* itemBoxSizer76 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer75->Add(itemBoxSizer76, 0, wxGROW|wxALL, 5);
  m_pwhistsaveCB = new wxCheckBox( itemPanel74, ID_CHECKBOX26, _("Save"), wxDefaultPosition, wxDefaultSize, 0 );
  m_pwhistsaveCB->SetValue(false);
  itemBoxSizer76->Add(m_pwhistsaveCB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_pwhistnumdfltSB = new wxSpinCtrl( itemPanel74, ID_SPINCTRL11, _T("0"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0 );
  itemBoxSizer76->Add(m_pwhistnumdfltSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText79 = new wxStaticText( itemPanel74, wxID_STATIC, _("previous passwords per entry"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer76->Add(itemStaticText79, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer80Static = new wxStaticBox(itemPanel74, wxID_ANY, _("Manage password history of current entries"));
  wxStaticBoxSizer* itemStaticBoxSizer80 = new wxStaticBoxSizer(itemStaticBoxSizer80Static, wxVERTICAL);
  itemBoxSizer75->Add(itemStaticBoxSizer80, 0, wxGROW|wxALL, 5);
  wxRadioButton* itemRadioButton81 = new wxRadioButton( itemPanel74, ID_PWHISTNOCHANGE, _("No change"), wxDefaultPosition, wxDefaultSize, 0 );
  itemRadioButton81->SetValue(false);
  itemStaticBoxSizer80->Add(itemRadioButton81, 0, wxALIGN_LEFT|wxALL, 5);

  wxRadioButton* itemRadioButton82 = new wxRadioButton( itemPanel74, ID_PWHISTSTOP, _("Stop saving previous passwords"), wxDefaultPosition, wxDefaultSize, 0 );
  itemRadioButton82->SetValue(false);
  itemStaticBoxSizer80->Add(itemRadioButton82, 0, wxALIGN_LEFT|wxALL, 5);

  wxRadioButton* itemRadioButton83 = new wxRadioButton( itemPanel74, ID_PWHISTSTART, _("Start saving previous passwords"), wxDefaultPosition, wxDefaultSize, 0 );
  itemRadioButton83->SetValue(false);
  itemStaticBoxSizer80->Add(itemRadioButton83, 0, wxALIGN_LEFT|wxALL, 5);

  wxRadioButton* itemRadioButton84 = new wxRadioButton( itemPanel74, ID_PWHISTSETMAX, _("Set maximum number of paswords saved to above value"), wxDefaultPosition, wxDefaultSize, 0 );
  itemRadioButton84->SetValue(false);
  itemStaticBoxSizer80->Add(itemRadioButton84, 0, wxALIGN_LEFT|wxALL, 5);

  m_pwhistapplyBN = new wxButton( itemPanel74, ID_PWHISTNOCHANGE, _("Apply"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStaticBoxSizer80->Add(m_pwhistapplyBN, 0, wxALIGN_LEFT|wxALL, 5);

  GetBookCtrl()->AddPage(itemPanel74, _("Password History"));

  wxPanel* itemPanel86 = new wxPanel( GetBookCtrl(), ID_PANEL5, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer87 = new wxBoxSizer(wxVERTICAL);
  itemPanel86->SetSizer(itemBoxSizer87);

  wxCheckBox* itemCheckBox88 = new wxCheckBox( itemPanel86, ID_CHECKBOX27, _("Clear clipboard upon minimize"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox88->SetValue(false);
  itemBoxSizer87->Add(itemCheckBox88, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox89 = new wxCheckBox( itemPanel86, ID_CHECKBOX, _("Clear clipboard upon exit"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox89->SetValue(false);
  itemBoxSizer87->Add(itemCheckBox89, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* clrClpTimerSizer = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer87->Add(clrClpTimerSizer, 0, wxGROW|wxALL, 0);
  m_secclrclpafterCB = new wxCheckBox( itemPanel86, ID_CHECKBOX_CLRCLP_TIMEOUT, _("Clear clipboard after"), wxDefaultPosition, wxDefaultSize, 0 );
  m_secclrclpafterCB->SetValue(true);
  clrClpTimerSizer->Add(m_secclrclpafterCB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  m_secclrclpsecsSB = new wxSpinCtrl( itemPanel86, ID_SPINCTRL_CLRCLP_SECS, _T("20"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 5, 300, 20 );
  clrClpTimerSizer->Add(m_secclrclpsecsSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  wxStaticText* clrClpSecsLbl = new wxStaticText( itemPanel86, wxID_STATIC, _("seconds"), wxDefaultPosition, wxDefaultSize, 0 );
  clrClpTimerSizer->Add(clrClpSecsLbl, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxCheckBox* itemCheckBox90 = new wxCheckBox( itemPanel86, ID_CHECKBOX1, _("Confirm item copy to clipboard"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox90->SetValue(false);
  itemBoxSizer87->Add(itemCheckBox90, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox91 = new wxCheckBox( itemPanel86, ID_CHECKBOX2, _("Lock password database on minimize"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox91->SetValue(false);
  itemBoxSizer87->Add(itemCheckBox91, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox92 = new wxCheckBox( itemPanel86, ID_CHECKBOX28, _("Lock password database on workstation lock"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox92->SetValue(false);
  itemBoxSizer87->Add(itemCheckBox92, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer93 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer87->Add(itemBoxSizer93, 0, wxGROW|wxALL, 0);
  m_seclockonidleCB = new wxCheckBox( itemPanel86, ID_CHECKBOX29, _("Lock password database after"), wxDefaultPosition, wxDefaultSize, 0 );
  m_seclockonidleCB->SetValue(false);
  itemBoxSizer93->Add(m_seclockonidleCB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_secidletimeoutSB = new wxSpinCtrl( itemPanel86, ID_SPINCTRL12, _T("0"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0 );
  itemBoxSizer93->Add(m_secidletimeoutSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText96 = new wxStaticText( itemPanel86, wxID_STATIC, _("minutes idle"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer93->Add(itemStaticText96, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  const uint32 minHashMemMiB = MIN_HASH_MEM_KIB / 1024;
  m_maxHashMemMiB = std::max<uint32>(minHashMemMiB, PWSfileV3::GetMaxTotalRamArgon2MemKiB() / 1024);

  wxBoxSizer* itemBoxSizer97 = new wxBoxSizer(wxVERTICAL);
  itemBoxSizer87->Add(itemBoxSizer97, 0, wxGROW|wxALL, 5);
  wxBoxSizer* itemBoxSizer97Header = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer97->Add(itemBoxSizer97Header, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText98 = new wxStaticText( itemPanel86, wxID_STATIC, _("Argon2 memory usage"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer97Header->Add(itemStaticText98, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  itemBoxSizer97Header->AddStretchSpacer(1);
  m_hashMemMiBSB = new wxSpinCtrl( itemPanel86, ID_SPINCTRL_MEM, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                   wxSP_ARROW_KEYS, static_cast<int>(minHashMemMiB), static_cast<int>(m_maxHashMemMiB),
                                   static_cast<int>(std::min<uint32>(DEFAULT_HASH_MEM_KIB / 1024, m_maxHashMemMiB)) );
  itemBoxSizer97Header->Add(m_hashMemMiBSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  wxStaticText* itemStaticTextMemUnit = new wxStaticText( itemPanel86, wxID_STATIC, _("MiB"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer97Header->Add(itemStaticTextMemUnit, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT|wxTOP|wxBOTTOM, 5);

  m_hashMemSlider = new wxSlider( itemPanel86, ID_SLIDER_MEM, 0, 0, 1000, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL );
  itemBoxSizer97->Add(m_hashMemSlider, 0, wxGROW|wxALL, 5);

  wxBoxSizer* itemBoxSizer100 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer97->Add(itemBoxSizer100, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText101 = new wxStaticText( itemPanel86, wxID_STATIC,
                                                      wxString::Format(_("%u MiB"), minHashMemMiB),
                                                      wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer100->Add(itemStaticText101, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  itemBoxSizer100->AddStretchSpacer(1);

  wxString maxMemLabel = (m_maxHashMemMiB >= 1024)
    ? wxString::Format(_("%u MiB (%.1f GiB)"), m_maxHashMemMiB, static_cast<double>(m_maxHashMemMiB) / 1024.0)
    : wxString::Format(_("%u MiB"), m_maxHashMemMiB);
  wxStaticText* itemStaticText102 = new wxStaticText( itemPanel86, wxID_STATIC, maxMemLabel, wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer100->Add(itemStaticText102, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxBoxSizer* itemBoxSizer98 = new wxBoxSizer(wxVERTICAL);
  itemBoxSizer87->Add(itemBoxSizer98, 0, wxGROW|wxALL, 5);
  wxBoxSizer* itemBoxSizer98Header = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer98->Add(itemBoxSizer98Header, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText99 = new wxStaticText( itemPanel86, wxID_STATIC, _("Argon2 passes"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer98Header->Add(itemStaticText99, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  itemBoxSizer98Header->AddStretchSpacer(1);
  m_hashPassesSB = new wxSpinCtrl( itemPanel86, ID_SPINCTRL_PASSES, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                   wxSP_ARROW_KEYS, static_cast<int>(MIN_HASH_PASSES), static_cast<int>(MAX_HASH_PASSES),
                                   static_cast<int>(DEFAULT_HASH_PASSES) );
  itemBoxSizer98Header->Add(m_hashPassesSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_hashPassesSliderCtrl = new wxSlider( itemPanel86, ID_SLIDER, static_cast<int>(DEFAULT_HASH_PASSES),
                                         static_cast<int>(MIN_HASH_PASSES), static_cast<int>(MAX_HASH_PASSES),
                                         wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL );
  itemBoxSizer98->Add(m_hashPassesSliderCtrl, 0, wxGROW|wxALL, 5);

  wxBoxSizer* itemBoxSizer101 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer98->Add(itemBoxSizer101, 0, wxGROW|wxALL, 0);
  wxStaticText* itemStaticText103 = new wxStaticText( itemPanel86, wxID_STATIC,
                                                      wxString::Format(_("Minimum (%u)"), MIN_HASH_PASSES),
                                                      wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer101->Add(itemStaticText103, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  itemBoxSizer101->AddStretchSpacer(1);

  wxStaticText* itemStaticText104 = new wxStaticText( itemPanel86, wxID_STATIC,
                                                      wxString::Format(_("Maximum (%u)"), MAX_HASH_PASSES),
                                                      wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer101->Add(itemStaticText104, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticBox* attBox = new wxStaticBox(itemPanel86, wxID_ANY, _("Encrypted Attachments"));
  wxStaticBoxSizer* attSizer = new wxStaticBoxSizer(attBox, wxVERTICAL);
  itemBoxSizer87->Add(attSizer, 0, wxGROW|wxALL, 5);

  wxBoxSizer* attSizeRow = new wxBoxSizer(wxHORIZONTAL);
  attSizer->Add(attSizeRow, 0, wxGROW|wxALL, 2);
  attSizeRow->Add(new wxStaticText(itemPanel86, wxID_STATIC, _("Maximum file size:")),
                  0, wxALIGN_CENTER_VERTICAL|wxALL, 4);
  m_attMaxSizeMiBSB = new wxSpinCtrl(itemPanel86, ID_SPINCTRL_ATT_MAX_MIB, wxT("10"),
                                     wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 100, 10);
  attSizeRow->Add(m_attMaxSizeMiBSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 4);
  attSizeRow->Add(new wxStaticText(itemPanel86, wxID_STATIC, _("MiB per attachment")),
                  0, wxALIGN_CENTER_VERTICAL|wxALL, 4);

  wxBoxSizer* attHashRow = new wxBoxSizer(wxHORIZONTAL);
  attSizer->Add(attHashRow, 0, wxGROW|wxALL, 2);
  attHashRow->Add(new wxStaticText(itemPanel86, wxID_STATIC, _("Record searchable hashes:")),
                  0, wxALIGN_CENTER_VERTICAL|wxALL, 4);
  m_attRecordSha256CB = new wxCheckBox(itemPanel86, ID_CHECKBOX_ATT_SHA256, _("SHA-256"));
  attHashRow->Add(m_attRecordSha256CB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 4);
  m_attRecordBlake2bCB = new wxCheckBox(itemPanel86, ID_CHECKBOX_ATT_BLAKE2B, _("BLAKE2b"));
  attHashRow->Add(m_attRecordBlake2bCB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 4);
  const wxString b3Label = PWSAttachment::IsBlake3Available()
      ? _("BLAKE3")
      : _("BLAKE3 (libblake3 not compiled in)");
  m_attRecordBlake3CB = new wxCheckBox(itemPanel86, ID_CHECKBOX_ATT_BLAKE3, b3Label);
  m_attRecordBlake3CB->Enable(PWSAttachment::IsBlake3Available());
  attHashRow->Add(m_attRecordBlake3CB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 4);

  GetBookCtrl()->AddPage(itemPanel86, _("Security"));

  wxPanel* itemPanel104 = new wxPanel( GetBookCtrl(), ID_PANEL6, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer105 = new wxBoxSizer(wxVERTICAL);
  itemPanel104->SetSizer(itemBoxSizer105);

  wxStaticBox* itemStaticBoxSizer106Static = new wxStaticBox(itemPanel104, wxID_ANY, _("System Tray"));
  wxStaticBoxSizer* itemStaticBoxSizer106 = new wxStaticBoxSizer(itemStaticBoxSizer106Static, wxVERTICAL);
  itemBoxSizer105->Add(itemStaticBoxSizer106, 0, wxGROW|wxALL, 5);
  m_sysusesystrayCB = new wxCheckBox( itemPanel104, ID_CHECKBOX30, _("Put icon in System Tray"), wxDefaultPosition, wxDefaultSize, 0 );
  m_sysusesystrayCB->SetValue(false);
  itemStaticBoxSizer106->Add(m_sysusesystrayCB, 0, wxALIGN_LEFT|wxALL, 5);

  wxBoxSizer* itemBoxSizer108 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer106->Add(itemBoxSizer108, 0, wxGROW|wxALL, 5);
  wxStaticText* itemStaticText109 = new wxStaticText( itemPanel104, wxID_STATIC, _("  Remember last"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer108->Add(itemStaticText109, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_sysmaxREitemsSB = new wxSpinCtrl( itemPanel104, ID_SPINCTRL13, _T("0"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0 );
  itemBoxSizer108->Add(m_sysmaxREitemsSB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText111 = new wxStaticText( itemPanel104, wxID_STATIC, _("used entries in System Tray menu"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer108->Add(itemStaticText111, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxCheckBox* itemCheckBox112 = new wxCheckBox( itemPanel104, ID_CHECKBOX31, _("Start Lumimaja at Login"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox112->SetValue(false);
  itemStaticBoxSizer106->Add(itemCheckBox112, 0, wxALIGN_LEFT|wxALL, 5);

  m_systrayWarning = new wxStaticText( itemPanel104, wxID_STATIC, _("There appears to be no system tray support in your current environment.\nAny related functionality may not work as expected."), wxDefaultPosition, wxDefaultSize, 0 );
  itemStaticBoxSizer106->Add(m_systrayWarning, 0, wxALIGN_LEFT|wxALL|wxEXPAND, 5);
  m_systrayWarning->SetForegroundColour(ThemeManager::GetErrorTextColour());
  m_systrayWarning->Hide();

  wxStaticBox* itemStaticBoxSizer113Static = new wxStaticBox(itemPanel104, wxID_ANY, _("Recent Lumimaja Databases"));
  wxStaticBoxSizer* itemStaticBoxSizer113 = new wxStaticBoxSizer(itemStaticBoxSizer113Static, wxVERTICAL);
  itemBoxSizer105->Add(itemStaticBoxSizer113, 0, wxGROW|wxALL, 5);
  wxBoxSizer* itemBoxSizer114 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer113->Add(itemBoxSizer114, 0, wxGROW|wxALL, 5);
  wxStaticText* itemStaticText115 = new wxStaticText( itemPanel104, wxID_STATIC, _("  Remember last"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer114->Add(itemStaticText115, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxSpinCtrl* itemSpinCtrl116 = new wxSpinCtrl( itemPanel104, ID_SPINCTRL, _T("0"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0 );
  itemBoxSizer114->Add(itemSpinCtrl116, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText117 = new wxStaticText( itemPanel104, wxID_STATIC, _("databases"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer114->Add(itemStaticText117, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxCheckBox* itemCheckBox118 = new wxCheckBox( itemPanel104, ID_CHECKBOX32, _("Recent Databases on File Menu rather than as a sub-menu"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox118->SetValue(false);
  itemStaticBoxSizer113->Add(itemCheckBox118, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox119 = new wxCheckBox( itemPanel104, ID_CHECKBOX33, _("Open database as read-only by default"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox119->SetValue(false);
  itemBoxSizer105->Add(itemCheckBox119, 0, wxALIGN_LEFT|wxALL, 5);

  wxCheckBox* itemCheckBox120 = new wxCheckBox( itemPanel104, ID_CHECKBOX34, _("Allow multiple instances"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox120->SetValue(false);
  itemBoxSizer105->Add(itemCheckBox120, 0, wxALIGN_LEFT|wxALL, 5);

#if defined(__WXX11__) || defined(__WXGTK__)
  wxCheckBox* itemCheckBox121 = new wxCheckBox( itemPanel104, ID_CHECKBOX39, _("Use Primary Selection for clipboard"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox121->SetValue(false);
  itemBoxSizer105->Add(itemCheckBox121, 0, wxALIGN_LEFT|wxALL, 5);
#endif

#if defined(__WXX11__) || defined(__WXGTK__)
  wxCheckBox* itemCheckBox122 = new wxCheckBox( itemPanel104, ID_CHECKBOX40, _("Use alternate AutoType method"), wxDefaultPosition, wxDefaultSize, 0 );
  itemCheckBox122->SetValue(false);
  itemCheckBox122->SetHelpText(_("When set, use XTEST for AutoType instead of XSendEvent.\nXSendEvent can handle more control keys, but may be blocked by some applications."));
  if (COptions::ShowToolTips())
    itemCheckBox122->SetToolTip(_("If AutoType doesn't work, setting this may help."));
  itemBoxSizer105->Add(itemCheckBox122, 0, wxALIGN_LEFT|wxALL, 5);
#endif

  wxArrayString itemRadioBox125Strings;
  itemRadioBox125Strings.Add(_("Black"));
  itemRadioBox125Strings.Add(_("Cyan"));
  itemRadioBox125Strings.Add(_("White"));
  itemRadioBox125Strings.Add(_("Yellow"));
  m_systrayclosediconcolourRB = new wxRadioBox( itemPanel104, ID_RADIOBOX, _("Initial tray icon color"), wxDefaultPosition, wxDefaultSize, itemRadioBox125Strings, 1, wxRA_SPECIFY_ROWS );
  m_systrayclosediconcolourRB->SetSelection(0);
  itemBoxSizer105->Add(m_systrayclosediconcolourRB, 0, wxGROW|wxALL, 5);

  GetBookCtrl()->AddPage(itemPanel104, _("System"));

  wxPanel* itemPanel123 = new wxPanel( GetBookCtrl(), ID_PANEL7, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxGrid* itemGrid124 = new wxGrid( itemPanel123, ID_GRID1, wxDefaultPosition, itemPanel123->ConvertDialogToPixels(wxSize(200, 150)), wxSUNKEN_BORDER|wxHSCROLL|wxVSCROLL );
  itemGrid124->SetDefaultColSize(100);
  itemGrid124->SetDefaultRowSize(25);
  itemGrid124->SetColLabelSize(25);
  itemGrid124->SetRowLabelSize(50);
  itemGrid124->CreateGrid(50, 2, wxGrid::wxGridSelectCells);

  GetBookCtrl()->AddPage(itemPanel123, _("Shortcuts"));

  // Set validators
  itemCheckBox4->SetValidator( wxGenericValidator(& m_saveimmediate) );
  itemCheckBox6->SetValidator( wxGenericValidator(& m_backupb4save) );
  itemCheckBox31->SetValidator( wxGenericValidator(& m_alwaysontop) );
  itemCheckBox32->SetValidator( wxGenericValidator(& m_showusernameintree) );
  itemCheckBox34->SetValidator( wxGenericValidator(& m_shownotesastipsinviews) );
  itemCheckBox35->SetValidator( wxGenericValidator(& m_pwshowinedit) );
  itemCheckBox36->SetValidator( wxGenericValidator(& m_notesshowinedit) );
  itemCheckBox37->SetValidator( wxGenericValidator(& m_wordwrapnotes) );
  itemCheckBox38->SetValidator( wxGenericValidator(& m_putgroups1st) );
  m_preexpirywarnCB->SetValidator( wxGenericValidator(& m_preexpirywarn) );
  itemRadioBox43->SetValidator( wxGenericValidator(& m_inittreeview) );
  itemCheckBox46->SetValidator( wxGenericValidator(& m_confirmdelete) );
  itemCheckBox47->SetValidator( wxGenericValidator(& m_maintaindatetimestamps) );
  itemCheckBox48->SetValidator( wxGenericValidator(& m_escexits) );
  itemCheckBox57->SetValidator( wxGenericValidator(& m_minauto) );
  itemTextCtrl60->SetValidator( wxGenericValidator(& m_autotypeStr) );
  itemCheckBox63->SetValidator( wxGenericValidator(& m_usedefuser) );
  itemCheckBox66->SetValidator( wxGenericValidator(& m_querysetdef) );
  itemTextCtrl69->SetValidator( wxGenericValidator(& m_otherbrowser) );
  itemCheckBox88->SetValidator( wxGenericValidator(& m_secclrclponmin) );
  itemCheckBox89->SetValidator( wxGenericValidator(& m_secclrclponexit) );
  itemCheckBox90->SetValidator( wxGenericValidator(& m_secconfrmcpy) );
  itemCheckBox91->SetValidator( wxGenericValidator(& m_seclockonmin) );
  itemCheckBox92->SetValidator( wxGenericValidator(& m_seclockonwinlock) );
  itemCheckBox112->SetValidator( wxGenericValidator(& m_sysstartup) );
  itemSpinCtrl116->SetValidator( wxGenericValidator(& m_sysmaxmru) );
  itemCheckBox118->SetValidator( wxGenericValidator(& m_sysmruonfilemenu) );
  itemCheckBox119->SetValidator( wxGenericValidator(& m_sysdefopenro) );
  itemCheckBox120->SetValidator( wxGenericValidator(& m_sysmultinst) );
#if defined(__WXX11__) || defined(__WXGTK__)
  itemCheckBox121->SetValidator( wxGenericValidator(& m_usePrimarySelection) );
#endif
#if defined(__WXX11__) || defined(__WXGTK__)
  itemCheckBox122->SetValidator( wxGenericValidator(& m_useAltAutoType) );
#endif
  // Connect events and objects
  m_usrbuprefixTxt->Connect(ID_TEXTCTRL9, wxEVT_SET_FOCUS, wxFocusEventHandler(COptions::OnBuPrefixTxtSetFocus), NULL, this);
////@end COptions content construction
}


/*!
 * Should we show tooltips?
 */

bool COptions::ShowToolTips()
{
  return true;
}

/*!
 * Get bitmap resources
 */

wxBitmap COptions::GetBitmapResource( const wxString& WXUNUSED(name) )
{
  // Bitmap retrieval
////@begin COptions bitmap retrieval
  return wxNullBitmap;
////@end COptions bitmap retrieval
}

/*!
 * Get icon resources
 */

wxIcon COptions::GetIconResource( const wxString& WXUNUSED(name) )
{
  // Icon retrieval
////@begin COptions icon retrieval
  return wxNullIcon;
////@end COptions icon retrieval
}

void COptions::PrefsToPropSheet()
{
  PWSprefs *prefs = PWSprefs::GetInstance();

  // Backup-related preferences
  m_saveimmediate = prefs->GetPref(PWSprefs::SaveImmediately);
  m_backupb4save = prefs->GetPref(PWSprefs::BackupBeforeEverySave);
  wxString buprefixValue = prefs->GetPref(PWSprefs::BackupPrefixValue).c_str();
  m_dfltbuprefixRB->SetValue(buprefixValue.empty());
  m_usrbuprefixRB->SetValue(!buprefixValue.empty());
  m_usrbuprefixTxt->SetValue(buprefixValue);
  int suffixIndex = prefs->GetPref(PWSprefs::BackupSuffix);
  m_busuffixCB->Select(suffixIndex);
  m_bumaxinc->SetValue(prefs->GetPref(PWSprefs::BackupMaxIncremented));
  wxString budirValue = prefs->GetPref(PWSprefs::BackupDir).c_str();
  m_dfltbudirRB->SetValue(budirValue.empty());
  m_usrbudirRB->SetValue(!budirValue.empty());
  m_usrbudirTxt->SetValue(budirValue);

  // display-related preferences
  m_alwaysontop = prefs->GetPref(PWSprefs::AlwaysOnTop);
  m_showusernameintree = prefs->GetPref(PWSprefs::ShowUsernameInTree);
  m_showpasswordintreeCB->SetValue(m_showusernameintree && prefs->
                                   GetPref(PWSprefs::ShowPasswordInTree));
  m_showpasswordintreeCB->Enable(m_showusernameintree);
  m_shownotesastipsinviews = prefs->
    GetPref(PWSprefs::ShowNotesAsTooltipsInViews);
  m_pwshowinedit = prefs->GetPref(PWSprefs::ShowPWDefault);
  m_notesshowinedit = prefs->GetPref(PWSprefs::ShowNotesDefault);
  m_wordwrapnotes = prefs->GetPref(PWSprefs::NotesWordWrap);
  m_putgroups1st = prefs->GetPref(PWSprefs::ExplorerTypeTree);
  if (m_maskPinnedTotpCB != nullptr) {
    m_maskPinnedTotpCB->SetValue(prefs->GetPref(PWSprefs::MaskPinnedTotp));
  }
  m_preexpirywarn = prefs->GetPref(PWSprefs::PreExpiryWarn);
  m_preexpirywarndaysSB->SetValue(prefs->GetPref(PWSprefs::PreExpiryWarnDays));
  m_preexpirywarndaysSB->Enable(m_preexpirywarn);
  m_inittreeview = prefs->GetPref(PWSprefs::TreeDisplayStatusAtOpen);
  if (m_appearanceSystemRB != nullptr && m_appearanceLightRB != nullptr && m_appearanceDarkRB != nullptr) {
    const int mode = std::clamp<int>(
        static_cast<int>(prefs->GetPref(PWSprefs::AppearanceMode)),
        PWSprefs::minAppearanceMode, PWSprefs::maxAppearanceMode);
    m_appearanceSystemRB->SetValue(mode == PWSprefs::AppearanceSystem);
    m_appearanceLightRB->SetValue(mode == PWSprefs::AppearanceLight);
    m_appearanceDarkRB->SetValue(mode == PWSprefs::AppearanceDark);
  }
  if (m_iconScaleCH != nullptr) {
    static constexpr std::array<int, 8> kIconScalePresets = {{75, 100, 125, 150, 175, 200, 250, 300}};
    const int scale = std::clamp<int>(
        static_cast<int>(prefs->GetPref(PWSprefs::IconScale)),
        PWSprefs::minIconScale, PWSprefs::maxIconScale);
    int bestIdx = 1; // 100%
    int bestDiff = std::abs(kIconScalePresets[1] - scale);
    for (size_t i = 0; i < kIconScalePresets.size(); ++i) {
      const int diff = std::abs(kIconScalePresets[i] - scale);
      if (diff < bestDiff) {
        bestDiff = diff;
        bestIdx = static_cast<int>(i);
      }
    }
    m_iconScaleCH->SetSelection(bestIdx);
  }
  m_notesFontDesc = towxstring(prefs->GetPref(PWSprefs::NotesFont));
  m_notesMonoFontDesc = towxstring(prefs->GetPref(PWSprefs::NotesMonoFont));
  UpdateNotesFontLabels();

  // Misc. preferences
  m_confirmdelete = !prefs->GetPref(PWSprefs::DeleteQuestion);
  m_maintaindatetimestamps = prefs->GetPref(PWSprefs::MaintainDateTimeStamps);
  m_escexits = prefs->GetPref(PWSprefs::EscExits);
  m_doubleclickaction = prefs->GetPref(PWSprefs::DoubleClickAction);
  if (m_doubleclickaction < 0 ||
      m_doubleclickaction >= int(sizeof(DCAStrings)/sizeof(DCAStrings[0])))
    m_doubleclickaction = 0;
  m_DCACB->SetValue(_(DCAStrings[m_doubleclickaction]));
  m_shiftdoubleclickaction = prefs->GetPref(PWSprefs::ShiftDoubleClickAction);
  if (m_shiftdoubleclickaction < 0 ||
      m_shiftdoubleclickaction >= int(sizeof(DCAStrings)/sizeof(DCAStrings[0])))
    m_shiftdoubleclickaction = 0;
  m_SDCACB->SetValue(_(DCAStrings[m_shiftdoubleclickaction]));
  m_minauto = prefs->GetPref(PWSprefs::MinimizeOnAutotype);
  m_autotypeStr = prefs->GetPref(PWSprefs::DefaultAutotypeString).c_str();
  if (m_autotypeStr.empty())
    m_autotypeStr = DEFAULT_AUTOTYPE;
  m_usedefuser = prefs->GetPref(PWSprefs::UseDefaultUser);
  m_defusernameTXT->SetValue(prefs->GetPref(PWSprefs::DefaultUsername).c_str());
  m_defusernameTXT->Enable(m_usedefuser);
  m_defusernameLBL->Enable(m_usedefuser);
  m_querysetdef = prefs->GetPref(PWSprefs::QuerySetDef);
  m_otherbrowser = prefs->GetPref(PWSprefs::AltBrowser).c_str();
  m_otherbrowserparams = prefs->GetPref(PWSprefs::AltBrowserCmdLineParms).c_str();

  // Password History preferences
  m_pwhistsaveCB->SetValue(prefs->GetPref(PWSprefs::SavePasswordHistory));
  m_pwhistnumdfltSB->SetValue(prefs->GetPref(PWSprefs::NumPWHistoryDefault));

  // Security preferences
  m_secclrclponmin = prefs->GetPref(PWSprefs::ClearClipboardOnMinimize);
  m_secclrclponexit = prefs->GetPref(PWSprefs::ClearClipboardOnExit);
  const bool clrClpTimeout = prefs->GetPref(PWSprefs::ClearClipboardAfterTimeout);
  m_secclrclpafterCB->SetValue(clrClpTimeout);
  m_secclrclpsecsSB->SetValue(static_cast<int>(
      std::clamp<unsigned int>(prefs->GetPref(PWSprefs::ClearClipboardTimeoutSeconds), 5U, 300U)));
  m_secclrclpsecsSB->Enable(clrClpTimeout);
  m_seclockonmin = prefs->GetPref(PWSprefs::DatabaseClear);
  m_secconfrmcpy = prefs->GetPref(PWSprefs::DontAskQuestion);
  m_seclockonwinlock = prefs->GetPref(PWSprefs::LockOnWindowLock);
  m_seclockonidleCB->SetValue(prefs->GetPref(PWSprefs::LockDBOnIdleTimeout));
  m_secidletimeoutSB->SetValue(prefs->GetPref(PWSprefs::IdleTimeout));
  PwsafeApp *app = dynamic_cast<PwsafeApp *>(wxTheApp);
  m_origHashPasses = app->GetHashPasses();
  const uint32 displayPasses = std::clamp(m_origHashPasses, MIN_HASH_PASSES, MAX_HASH_PASSES);
  m_hashPassesSlider = static_cast<int>(displayPasses);

  m_origHashMemKiB = app->GetHashMemKiB();
  const uint32 minHashMemMiB = MIN_HASH_MEM_KIB / 1024;
  const uint32 origMemMiB = std::clamp<uint32>(
      (m_origHashMemKiB + 512U) / 1024U, minHashMemMiB, m_maxHashMemMiB);

  m_syncingArgon2Controls = true;
  if (m_hashPassesSB) {
    m_hashPassesSB->SetValue(static_cast<int>(displayPasses));
  }
  if (m_hashPassesSliderCtrl) {
    m_hashPassesSliderCtrl->SetValue(static_cast<int>(displayPasses));
  }
  if (m_hashMemMiBSB) {
    m_hashMemMiBSB->SetValue(static_cast<int>(origMemMiB));
  }
  if (m_hashMemSlider) {
    int sliderPos = 0;
    if (m_maxHashMemMiB > minHashMemMiB && origMemMiB > minHashMemMiB) {
      if (origMemMiB >= m_maxHashMemMiB) {
        sliderPos = 1000;
      } else {
        const double t = std::log(static_cast<double>(origMemMiB) / minHashMemMiB) /
                         std::log(static_cast<double>(m_maxHashMemMiB) / minHashMemMiB);
        sliderPos = std::clamp<int>(static_cast<int>(std::lround(t * 1000.0)), 0, 1000);
      }
    }
    m_hashMemKiBSlider = sliderPos;
    m_hashMemSlider->SetValue(sliderPos);
  }
  m_syncingArgon2Controls = false;
  m_hashMemModified = false;
  m_hashPassesModified = false;

  if (m_attMaxSizeMiBSB != nullptr) {
    m_attMaxSizeMiBSB->SetValue(
        std::clamp<int>(static_cast<int>(prefs->GetPref(PWSprefs::AttachmentMaxSizeMiB)), 1, 100));
  }
  if (m_attRecordSha256CB != nullptr) {
    m_attRecordSha256CB->SetValue(prefs->GetPref(PWSprefs::AttachmentRecordSha256));
  }
  if (m_attRecordBlake2bCB != nullptr) {
    m_attRecordBlake2bCB->SetValue(prefs->GetPref(PWSprefs::AttachmentRecordBlake2b));
  }
  if (m_attRecordBlake3CB != nullptr) {
    m_attRecordBlake3CB->SetValue(PWSAttachment::IsBlake3Available() &&
                                  prefs->GetPref(PWSprefs::AttachmentRecordBlake3));
  }

  // System preferences
  m_sysmaxREitemsSB->SetValue(prefs->GetPref(PWSprefs::MaxREItems));
  m_sysusesystrayCB->SetValue(prefs->GetPref(PWSprefs::UseSystemTray));
  m_systrayclosediconcolourRB->SetSelection(prefs->GetPref(PWSprefs::ClosedTrayIconColour));
  if (!wxTaskBarIcon::IsAvailable()) {
    m_systrayWarning->Show();
    Layout();
  }
  m_sysstartup = false; // XXX TBD
  m_sysmaxmru = prefs->GetPref(PWSprefs::MaxMRUItems);
  m_sysmruonfilemenu = prefs->GetPref(PWSprefs::MRUOnFileMenu);
  m_sysdefopenro = prefs->GetPref(PWSprefs::DefaultOpenRO);
  m_sysmultinst = prefs->GetPref(PWSprefs::MultipleInstances);
#if defined(__X__) || defined(__WXGTK__)
  m_usePrimarySelection = prefs->GetPref(PWSprefs::UsePrimarySelectionForClipboard);
  m_useAltAutoType = prefs->GetPref(PWSprefs::UseAltAutoType);
#endif
}

static int DCAStr2Int(const wxString &str)
{
  for (int i = 0; i < int(sizeof(DCAStrings)/sizeof(DCAStrings[0])); ++i)
    if (str == _(DCAStrings[i])) {
      return i;
    }
  ASSERT(0);
  return -1;
}

void COptions::PropSheetToPrefs()
{
  PWSprefs *prefs = PWSprefs::GetInstance();
  // Backup-related preferences
  prefs->SetPref(PWSprefs::BackupBeforeEverySave, m_backupb4save);
  wxString buprefixValue;
  if (m_usrbuprefixRB->GetValue())
    buprefixValue = m_usrbuprefixTxt->GetValue();
  prefs->SetPref(PWSprefs::BackupPrefixValue, tostringx(buprefixValue));
  int suffixIndex = m_busuffixCB->GetCurrentSelection();
  prefs->SetPref(PWSprefs::BackupSuffix, suffixIndex);
  if (suffixIndex == INC_SFX)
    prefs->SetPref(PWSprefs::BackupMaxIncremented, m_bumaxinc->GetValue());
  wxString budirValue;
  if (m_usrbudirRB->GetValue())
    budirValue = m_usrbudirTxt->GetValue();
  prefs->SetPref(PWSprefs::BackupDir, tostringx(budirValue));

  // display-related preferences
  prefs->SetPref(PWSprefs::AlwaysOnTop, m_alwaysontop);
  // set/clear wxSTAY_ON_TOP flag accordingly:
  long flags = GetParent()->GetWindowStyleFlag();
  if (m_alwaysontop)
    flags |= wxSTAY_ON_TOP;
  else
    flags &= ~wxSTAY_ON_TOP;
  GetParent()->SetWindowStyleFlag(flags);

  prefs->SetPref(PWSprefs::ShowNotesAsTooltipsInViews,
                 m_shownotesastipsinviews);
  prefs->SetPref(PWSprefs::NotesWordWrap, m_wordwrapnotes);
  prefs->SetPref(PWSprefs::ExplorerTypeTree, m_putgroups1st);
  if (m_maskPinnedTotpCB != nullptr) {
    prefs->SetPref(PWSprefs::MaskPinnedTotp, m_maskPinnedTotpCB->GetValue());
  }
  prefs->SetPref(PWSprefs::PreExpiryWarn, m_preexpirywarn);
  if (m_preexpirywarn)
    prefs->SetPref(PWSprefs::PreExpiryWarnDays,
                   m_preexpirywarndaysSB->GetValue());
  prefs->SetPref(PWSprefs::NotesFont, tostringx(m_notesFontDesc));
  prefs->SetPref(PWSprefs::NotesMonoFont, tostringx(m_notesMonoFontDesc));
  if (m_iconScaleCH != nullptr) {
    static constexpr std::array<int, 8> kIconScalePresets = {{75, 100, 125, 150, 175, 200, 250, 300}};
    const int sel = m_iconScaleCH->GetSelection();
    const int scale = (sel >= 0 && static_cast<size_t>(sel) < kIconScalePresets.size())
                          ? kIconScalePresets[static_cast<size_t>(sel)]
                          : PWSprefs::defaultIconScale;
    prefs->SetPref(PWSprefs::IconScale, static_cast<unsigned int>(scale));
  }
  if (m_appearanceSystemRB != nullptr && m_appearanceLightRB != nullptr && m_appearanceDarkRB != nullptr) {
    int mode = PWSprefs::AppearanceSystem;
    if (m_appearanceLightRB->GetValue()) {
      mode = PWSprefs::AppearanceLight;
    } else if (m_appearanceDarkRB->GetValue()) {
      mode = PWSprefs::AppearanceDark;
    }
    prefs->SetPref(PWSprefs::AppearanceMode, static_cast<unsigned int>(mode));
    ThemeManager::ApplyMode(mode);
  }

  // Misc. preferences
  prefs->SetPref(PWSprefs::DeleteQuestion, !m_confirmdelete);
  prefs->SetPref(PWSprefs::EscExits, m_escexits);
  m_doubleclickaction = DCAStr2Int(m_DCACB->GetValue());
  prefs->SetPref(PWSprefs::DoubleClickAction, m_doubleclickaction);
  m_shiftdoubleclickaction = DCAStr2Int(m_SDCACB->GetValue());
  prefs->SetPref(PWSprefs::ShiftDoubleClickAction, m_shiftdoubleclickaction);
  prefs->SetPref(PWSprefs::MinimizeOnAutotype, m_minauto);
  prefs->SetPref(PWSprefs::QuerySetDef, m_querysetdef);
  prefs->SetPref(PWSprefs::AltBrowser, tostringx(m_otherbrowser));
  prefs->SetPref(PWSprefs::AltBrowserCmdLineParms,
                 tostringx(m_otherbrowserparams));

  // Password History preferences

  // Security preferences
  prefs->SetPref(PWSprefs::ClearClipboardOnMinimize, m_secclrclponmin);
  prefs->SetPref(PWSprefs::ClearClipboardOnExit, m_secclrclponexit);
  const bool clrClpTimeout = m_secclrclpafterCB->GetValue();
  prefs->SetPref(PWSprefs::ClearClipboardAfterTimeout, clrClpTimeout);
  prefs->SetPref(PWSprefs::ClearClipboardTimeoutSeconds,
                 static_cast<unsigned int>(std::clamp(m_secclrclpsecsSB->GetValue(), 5, 300)));
  PWSclipboard::GetInstance()->UpdateAutoClearConfig();
  prefs->SetPref(PWSprefs::DatabaseClear, m_seclockonmin);
  prefs->SetPref(PWSprefs::DontAskQuestion, m_secconfrmcpy);
  prefs->SetPref(PWSprefs::LockOnWindowLock, m_seclockonwinlock);
  PwsafeApp *app = dynamic_cast<PwsafeApp *>(wxTheApp);
  if (m_hashPassesModified && m_hashPassesSB != NULL) {
    const uint32 passes = std::clamp<uint32>(
        static_cast<uint32>(std::max(0, m_hashPassesSB->GetValue())),
        MIN_HASH_PASSES, MAX_HASH_PASSES);
    m_hashPassesSlider = static_cast<int>(passes);
    app->SetHashPasses(passes);
  }

  if (m_hashMemModified && m_hashMemMiBSB != NULL) {
    const uint32 minHashMemMiB = MIN_HASH_MEM_KIB / 1024;
    const uint32 memMiB = std::clamp<uint32>(
        static_cast<uint32>(std::max(0, m_hashMemMiBSB->GetValue())),
        minHashMemMiB, m_maxHashMemMiB);
    app->SetHashMemKiB(memMiB * 1024U);
  }

  if (m_attMaxSizeMiBSB != nullptr) {
    prefs->SetPref(PWSprefs::AttachmentMaxSizeMiB,
                   static_cast<unsigned int>(std::clamp(m_attMaxSizeMiBSB->GetValue(), 1, 100)));
  }
  if (m_attRecordSha256CB != nullptr) {
    prefs->SetPref(PWSprefs::AttachmentRecordSha256, m_attRecordSha256CB->GetValue());
  }
  if (m_attRecordBlake2bCB != nullptr) {
    prefs->SetPref(PWSprefs::AttachmentRecordBlake2b, m_attRecordBlake2bCB->GetValue());
  }
  if (m_attRecordBlake3CB != nullptr && PWSAttachment::IsBlake3Available()) {
    prefs->SetPref(PWSprefs::AttachmentRecordBlake3, m_attRecordBlake3CB->GetValue());
  }

  // System preferences
  prefs->SetPref(PWSprefs::MaxREItems, m_sysmaxREitemsSB->GetValue());
  prefs->SetPref(PWSprefs::UseSystemTray, m_sysusesystrayCB->GetValue());
  prefs->SetPref(PWSprefs::ClosedTrayIconColour, m_systrayclosediconcolourRB->GetSelection());
  m_sysstartup = false; // XXX TBD
  prefs->SetPref(PWSprefs::MaxMRUItems, m_sysmaxmru);
  prefs->SetPref(PWSprefs::MRUOnFileMenu, m_sysmruonfilemenu);
  prefs->SetPref(PWSprefs::DefaultOpenRO, m_sysdefopenro);
  prefs->SetPref(PWSprefs::MultipleInstances, m_sysmultinst);
#if defined(__X__) || defined(__WXGTK__)
  prefs->SetPref(PWSprefs::UsePrimarySelectionForClipboard, m_usePrimarySelection);
  PWSclipboard::GetInstance()->UsePrimarySelection(m_usePrimarySelection);
  prefs->SetPref(PWSprefs::UseAltAutoType, m_useAltAutoType);
#endif

  // Now do a bit of trickery to find the new preferences to be stored in
  // the database as a string but without updating the actual preferences
  // which needs to be done via a Command so that it can be Undone & Redone

  // Initialise a copy of the DB preferences
  prefs->SetupCopyPrefs();

  // Update them - last parameter of SetPref and Store is: "bUseCopy = true"
  // In PropertyPage alphabetic order
  prefs->SetPref(PWSprefs::SaveImmediately, m_saveimmediate, true);
  prefs->SetPref(PWSprefs::ShowPWDefault, m_pwshowinedit, true);

  prefs->SetPref(PWSprefs::ShowUsernameInTree, m_showusernameintree, true);
  prefs->SetPref(PWSprefs::ShowPasswordInTree, m_showpasswordintreeCB->GetValue(), true);

  prefs->SetPref(PWSprefs::TreeDisplayStatusAtOpen, m_inittreeview, true);
  prefs->SetPref(PWSprefs::ShowNotesDefault, m_notesshowinedit, true);
  prefs->SetPref(PWSprefs::MaintainDateTimeStamps, m_maintaindatetimestamps, true);
  prefs->SetPref(PWSprefs::UseDefaultUser, m_usedefuser, true);
  prefs->SetPref(PWSprefs::DefaultUsername, tostringx(m_defusernameTXT->GetValue()), true);

  if (m_autotypeStr.empty() || m_autotypeStr == DEFAULT_AUTOTYPE)
      prefs->SetPref(PWSprefs::DefaultAutotypeString, wxT(""), true);
  else
    prefs->SetPref(PWSprefs::DefaultAutotypeString, tostringx(m_autotypeStr), true);

  prefs->SetPref(PWSprefs::LockDBOnIdleTimeout, m_seclockonidleCB->GetValue(), true);
  prefs->SetPref(PWSprefs::IdleTimeout, m_secidletimeoutSB->GetValue(), true);
  wxGetApp().ConfigureIdleTimer();
}

void COptions::OnOk(wxCommandEvent& /* evt */)
{
  if (Validate() && TransferDataFromWindow()) {
    PropSheetToPrefs();
    if (PWSMenuShortcuts::GetShortcutsManager()->IsDirty()) {
      PWSMenuShortcuts::GetShortcutsManager()->ApplyEditedShortcuts();
    }
    EndModal(wxID_OK);
  }
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX11
 */

void COptions::OnBackupB4SaveClick( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow()) {
    m_dfltbuprefixRB->Enable(m_backupb4save);
    m_usrbuprefixRB->Enable(m_backupb4save);
    m_usrbuprefixTxt->Enable(m_backupb4save);
    m_busuffixCB->Enable(m_backupb4save);
    m_bumaxinc->Enable(m_backupb4save);
  }
}


/*!
 * wxEVT_COMMAND_RADIOBUTTON_SELECTED event handler for ID_RADIOBUTTON4
 */

void COptions::OnBuPrefix( wxCommandEvent& evt )
{
  evt.Skip();
}


/*!
 * wxEVT_SET_FOCUS event handler for ID_TEXTCTRL9
 */

void COptions::OnBuPrefixTxtSetFocus( wxFocusEvent& /* evt */ )
{
  m_dfltbuprefixRB->SetValue(false);
  m_usrbuprefixRB->SetValue(true);
}


/*!
 * wxEVT_COMMAND_COMBOBOX_SELECTED event handler for ID_COMBOBOX2
 */

void COptions::OnSuffixCBSet( wxCommandEvent& /* evt */ )
{
  int suffixIndex = m_busuffixCB->GetCurrentSelection();
  wxString example = m_usrbuprefixTxt->GetValue();

  if (example.empty())
    example = wxT("lumimaja"); // XXXX get current file's basename!

  m_bumaxinc->Enable(suffixIndex == INC_SFX);
  switch (suffixIndex) {
  case NO_SFX:
    m_suffixExample->SetLabel(wxEmptyString);
    break;
  case TS_SFX: {
    time_t now;
    time(&now);
    wxString datetime = PWSUtil::ConvertToDateTimeString(now,
                                                         PWSUtil::TMC_EXPORT_IMPORT).c_str();
      example += wxT("_");
      example = example + datetime.Left(4) +  // YYYY
        datetime.Mid(5,2) +  // MM
        datetime.Mid(8,2) +  // DD
        wxT("_") +
        datetime.Mid(11,2) +  // HH
        datetime.Mid(14,2) +  // MM
        datetime.Mid(17,2);   // SS
  }
    break;
  case INC_SFX:
    example += wxT("_001");
    break;
  default:
    break;
  }
  m_suffixExample->SetLabel(example);
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_BUTTON
 */

void COptions::OnBuDirBrowseClick( wxCommandEvent& /* evt */ )
{
  wxDirDialog dirdlg(this);
  int status = dirdlg.ShowModal();
  if (status == wxID_OK)
    m_usrbudirTxt->SetValue(dirdlg.GetPath());
}


/*!
 * wxEVT_COMMAND_RADIOBUTTON_SELECTED event handler for ID_RADIOBUTTON6
 */

void COptions::OnBuDirRB( wxCommandEvent& /* evt */ )
{
    bool enable = m_usrbudirRB->GetValue();
    m_usrbudirTxt->Enable(enable);
    m_buDirBN->Enable(enable);
}



/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX13
 */

void COptions::OnShowUsernameInTreeCB( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow()) {
    if (!m_showusernameintree)
      m_showpasswordintreeCB->SetValue(false);
    m_showpasswordintreeCB->Enable(m_showusernameintree);
  }
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX19
 */

void COptions::OnPreExpiryWarnClick( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow()) {
    m_preexpirywarndaysSB->Enable(m_preexpirywarn);
  }
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX24
 */

void COptions::OnUseDefaultUserClick( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow()) {
    m_defusernameTXT->Enable(m_usedefuser);
    m_defusernameLBL->Enable(m_usedefuser);
  }
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_BUTTON8
 */

void COptions::OnBrowseLocationClick( wxCommandEvent& /* evt */ )
{
  wxFileDialog fd(this, _("Select a Browser"));
  if (Validate() && TransferDataFromWindow()) {
    fd.SetPath(m_otherbrowser);
  }
  if (fd.ShowModal() == wxID_OK) {
    m_otherbrowser = fd.GetPath();
    Validate() && TransferDataToWindow();
  }
}

/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX26
 */

void COptions::OnPWHistSaveClick( wxCommandEvent& /* evt */ )
{
  m_pwhistnumdfltSB->Enable(m_pwhistsaveCB->GetValue());
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_PWHISTNOCHANGE
 */

void COptions::OnPWHistApply( wxCommandEvent& evt )
{
  // XXX TBD - send this to someone who knows how to deal with it!

  evt.Skip();
}


/*!
 * wxEVT_COMMAND_RADIOBUTTON_SELECTED event handler for ID_RADIOBUTTON8
 */

void COptions::OnPWHistRB( wxCommandEvent& evt )
{
  int id = evt.GetId();
  m_pwhistapplyBN->Enable(id != ID_PWHISTNOCHANGE);
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX29
 */

void COptions::OnLockOnIdleClick( wxCommandEvent& /* evt */)
{
  m_secidletimeoutSB->Enable(m_seclockonidleCB->GetValue());
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX30
 */

void COptions::OnUseSystrayClick( wxCommandEvent& /* evt */)
{
  m_sysmaxREitemsSB->Enable(m_sysusesystrayCB->GetValue());
  m_systrayclosediconcolourRB->Enable(m_sysusesystrayCB->GetValue());
}

void COptions::OnPageChanging(wxBookCtrlEvent& evt)
{
  const int from = evt.GetOldSelection();
  if (from != -1) {
    wxWindow* page = GetBookCtrl()->GetPage(from);
    //note that wxWindow::Validate() validates child windows
    //we need to validate the page itself, so we call its Validator directly
    wxValidator* validator = page->GetValidator();
    if (validator && !validator->Validate(this))
      evt.Veto();
  }
}

namespace {

int SliderPosToMemMiB(int pos, uint32 minMiB, uint32 maxMiB)
{
  if (maxMiB <= minMiB || pos <= 0) {
    return static_cast<int>(minMiB);
  }
  if (pos >= 1000) {
    return static_cast<int>(maxMiB);
  }
  const double t = static_cast<double>(pos) / 1000.0;
  const double ratio = static_cast<double>(maxMiB) / static_cast<double>(minMiB);
  const long val = std::lround(static_cast<double>(minMiB) * std::pow(ratio, t));
  return static_cast<int>(std::clamp<long>(val, static_cast<long>(minMiB), static_cast<long>(maxMiB)));
}

int MemMiBToSliderPos(uint32 memMiB, uint32 minMiB, uint32 maxMiB)
{
  if (maxMiB <= minMiB || memMiB <= minMiB) {
    return 0;
  }
  if (memMiB >= maxMiB) {
    return 1000;
  }
  const double t = std::log(static_cast<double>(memMiB) / static_cast<double>(minMiB)) /
                   std::log(static_cast<double>(maxMiB) / static_cast<double>(minMiB));
  return std::clamp<int>(static_cast<int>(std::lround(t * 1000.0)), 0, 1000);
}

} // namespace

void COptions::OnHashMemSlider(wxCommandEvent& /* evt */)
{
  if (m_syncingArgon2Controls || m_hashMemSlider == NULL || m_hashMemMiBSB == NULL) {
    return;
  }
  m_syncingArgon2Controls = true;
  const int pos = m_hashMemSlider->GetValue();
  m_hashMemKiBSlider = pos;
  const int memMiB = SliderPosToMemMiB(pos, MIN_HASH_MEM_KIB / 1024, m_maxHashMemMiB);
  m_hashMemMiBSB->SetValue(memMiB);
  m_hashMemModified = true;
  m_syncingArgon2Controls = false;
}

void COptions::OnHashMemSpin(wxSpinEvent& /* evt */)
{
  if (m_syncingArgon2Controls || m_hashMemSlider == NULL || m_hashMemMiBSB == NULL) {
    return;
  }
  m_syncingArgon2Controls = true;
  const uint32 minMiB = MIN_HASH_MEM_KIB / 1024;
  const uint32 memMiB = std::clamp<uint32>(
      static_cast<uint32>(std::max(0, m_hashMemMiBSB->GetValue())), minMiB, m_maxHashMemMiB);
  const int pos = MemMiBToSliderPos(memMiB, minMiB, m_maxHashMemMiB);
  m_hashMemKiBSlider = pos;
  m_hashMemSlider->SetValue(pos);
  m_hashMemModified = true;
  m_syncingArgon2Controls = false;
}

void COptions::OnHashMemText(wxCommandEvent& evt)
{
  if (m_syncingArgon2Controls || m_hashMemSlider == NULL || m_hashMemMiBSB == NULL) {
    evt.Skip();
    return;
  }
  m_syncingArgon2Controls = true;
  const uint32 minMiB = MIN_HASH_MEM_KIB / 1024;
  const uint32 memMiB = std::clamp<uint32>(
      static_cast<uint32>(std::max(0, m_hashMemMiBSB->GetValue())), minMiB, m_maxHashMemMiB);
  const int pos = MemMiBToSliderPos(memMiB, minMiB, m_maxHashMemMiB);
  m_hashMemKiBSlider = pos;
  m_hashMemSlider->SetValue(pos);
  m_hashMemModified = true;
  m_syncingArgon2Controls = false;
  evt.Skip();
}

void COptions::OnHashPassesSlider(wxCommandEvent& /* evt */)
{
  if (m_syncingArgon2Controls || m_hashPassesSliderCtrl == NULL || m_hashPassesSB == NULL) {
    return;
  }
  m_syncingArgon2Controls = true;
  const int passes = m_hashPassesSliderCtrl->GetValue();
  m_hashPassesSlider = passes;
  m_hashPassesSB->SetValue(passes);
  m_hashPassesModified = true;
  m_syncingArgon2Controls = false;
}

void COptions::OnHashPassesSpin(wxSpinEvent& /* evt */)
{
  if (m_syncingArgon2Controls || m_hashPassesSliderCtrl == NULL || m_hashPassesSB == NULL) {
    return;
  }
  m_syncingArgon2Controls = true;
  const int passes = std::clamp<int>(
      m_hashPassesSB->GetValue(), static_cast<int>(MIN_HASH_PASSES), static_cast<int>(MAX_HASH_PASSES));
  m_hashPassesSlider = passes;
  m_hashPassesSliderCtrl->SetValue(passes);
  m_hashPassesModified = true;
  m_syncingArgon2Controls = false;
}

void COptions::OnHashPassesText(wxCommandEvent& evt)
{
  if (m_syncingArgon2Controls || m_hashPassesSliderCtrl == NULL || m_hashPassesSB == NULL) {
    evt.Skip();
    return;
  }
  m_syncingArgon2Controls = true;
  const int passes = std::clamp<int>(
      m_hashPassesSB->GetValue(), static_cast<int>(MIN_HASH_PASSES), static_cast<int>(MAX_HASH_PASSES));
  m_hashPassesSlider = passes;
  m_hashPassesSliderCtrl->SetValue(passes);
  m_hashPassesModified = true;
  m_syncingArgon2Controls = false;
  evt.Skip();
}

void COptions::UpdateNotesFontLabels()
{
  if (m_notesNormalFontLBL != NULL) {
    if (!m_notesFontDesc.IsEmpty()) {
      wxFont f(m_notesFontDesc);
      m_notesNormalFontLBL->SetLabel(f.IsOk() ? f.GetNativeFontInfoUserDesc() : m_notesFontDesc);
    } else {
      m_notesNormalFontLBL->SetLabel(_("Default"));
    }
  }
  if (m_notesNormalFontResetBN != NULL) {
    m_notesNormalFontResetBN->Enable(!m_notesFontDesc.IsEmpty());
  }

  if (m_notesMonoFontLBL != NULL) {
    if (!m_notesMonoFontDesc.IsEmpty()) {
      wxFont f(m_notesMonoFontDesc);
      m_notesMonoFontLBL->SetLabel(f.IsOk() ? f.GetNativeFontInfoUserDesc() : m_notesMonoFontDesc);
    } else {
      m_notesMonoFontLBL->SetLabel(_("Default (Monospace)"));
    }
  }
  if (m_notesMonoFontResetBN != NULL) {
    m_notesMonoFontResetBN->Enable(!m_notesMonoFontDesc.IsEmpty());
  }
}

void COptions::OnSelectNotesFont(wxCommandEvent& /* evt */)
{
  wxFont currentFont = GetFont();
  if (!m_notesFontDesc.IsEmpty()) {
    wxFont parsed(m_notesFontDesc);
    if (parsed.IsOk()) {
      currentFont = parsed;
    }
  }
  wxFont newFont = ::wxGetFontFromUser(this, currentFont, _("Select Notes Normal Font"));
  if (newFont.IsOk()) {
    m_notesFontDesc = newFont.GetNativeFontInfoDesc();
    UpdateNotesFontLabels();
  }
}

void COptions::OnResetNotesFont(wxCommandEvent& /* evt */)
{
  m_notesFontDesc.clear();
  UpdateNotesFontLabels();
}

void COptions::OnSelectNotesMonoFont(wxCommandEvent& /* evt */)
{
  wxFont currentFont = GetNotesMonoFont(GetFont());
  if (!m_notesMonoFontDesc.IsEmpty()) {
    wxFont parsed(m_notesMonoFontDesc);
    if (parsed.IsOk()) {
      currentFont = parsed;
    }
  }
  wxFont newFont = ::wxGetFontFromUser(this, currentFont, _("Select Notes Monospace Font"));
  if (newFont.IsOk()) {
    m_notesMonoFontDesc = newFont.GetNativeFontInfoDesc();
    UpdateNotesFontLabels();
  }
}

void COptions::OnResetNotesMonoFont(wxCommandEvent& /* evt */)
{
  m_notesMonoFontDesc.clear();
  UpdateNotesFontLabels();
}

void COptions::OnClearClipboardTimeoutClick(wxCommandEvent& evt)
{
  if (m_secclrclpsecsSB != NULL) {
    m_secclrclpsecsSB->Enable(evt.IsChecked());
  }
}

