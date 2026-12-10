/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file addeditpropsheet.cpp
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
#include <wx/datetime.h>
#include <wx/filedlg.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <sodium/utils.h>
#include <sstream>
#include <string>
#include <vector>
#include "core/Attachment.h"
#include "core/PWSprefs.h"
#include "core/TotpCore.h"
#include "PassphraseGenDlg.h"
#include "pwsqrcodedlg.h"
#include "pwsclip.h"
#include "core/PWCharPool.h"
#include "core/PWHistory.h"
#include "core/UIinterface.h"
#include "os/run.h"

#include "addeditpropsheet.h"
#include "./wxutils.h"

#include <algorithm>

#ifdef __WXMSW__
#include <wx/msw/msvcrt.h>
#endif

////@begin XPM images
////@end XPM images

/*!
 * AddEditPropSheet type definition
 */

IMPLEMENT_CLASS( AddEditPropSheet, wxPropertySheetDialog )


/*!
 * AddEditPropSheet event table definition
 */

BEGIN_EVENT_TABLE( AddEditPropSheet, wxPropertySheetDialog )

  EVT_BUTTON( wxID_OK, AddEditPropSheet::OnOk )
////@begin AddEditPropSheet event table entries
  EVT_BUTTON( ID_BUTTON2, AddEditPropSheet::OnShowHideClick )
  EVT_BUTTON( ID_BUTTON3, AddEditPropSheet::OnGenerateButtonClick )
  EVT_BUTTON( ID_PASSPHRASE_BTN, AddEditPropSheet::OnPassphraseButtonClick )
  EVT_BUTTON( ID_GO_BTN, AddEditPropSheet::OnGoButtonClick )
  EVT_BUTTON( ID_SEND_BTN, AddEditPropSheet::OnSendButtonClick )
  EVT_BUTTON( ID_VIEW_TOTP_BTN, AddEditPropSheet::OnViewHideTotpClick )
  EVT_BUTTON( ID_COPY_TOTP_BTN, AddEditPropSheet::OnCopyTotpClick )
  EVT_BUTTON( ID_TOTP_QR_BTN, AddEditPropSheet::OnTotpQrClick )
  EVT_TEXT( ID_TEXTCTRL_TOTP, AddEditPropSheet::OnTotpKeyChanged )
  EVT_TIMER( ID_TOTP_TIMER, AddEditPropSheet::OnTotpTimer )
  EVT_TOGGLEBUTTON( ID_NOTES_MONO_BTN, AddEditPropSheet::OnNotesMonoToggle )
  EVT_SIZE( AddEditPropSheet::OnSize )
  EVT_BUTTON( ID_ATT_ADD_BTN, AddEditPropSheet::OnAttAddClick )
  EVT_BUTTON( ID_ATT_REFRESH_BTN, AddEditPropSheet::OnAttRefreshClick )
  EVT_BUTTON( ID_ATT_SAVE_BTN, AddEditPropSheet::OnAttSaveClick )
  EVT_BUTTON( ID_ATT_PREVIEW_BTN, AddEditPropSheet::OnAttPreviewClick )
  EVT_BUTTON( ID_ATT_COPY_HASHES_BTN, AddEditPropSheet::OnAttCopyHashesClick )
  EVT_BUTTON( ID_ATT_REMOVE_BTN, AddEditPropSheet::OnAttRemoveClick )
  EVT_LIST_ITEM_SELECTED( ID_ATT_LIST, AddEditPropSheet::OnAttSelectionChanged )
  EVT_LIST_ITEM_DESELECTED( ID_ATT_LIST, AddEditPropSheet::OnAttSelectionChanged )
  EVT_LIST_ITEM_ACTIVATED( ID_ATT_LIST, AddEditPropSheet::OnAttItemActivated )
  EVT_LIST_COL_END_DRAG( ID_ATT_LIST, AddEditPropSheet::OnAttColEndDrag )
  EVT_CHECKBOX( ID_CHECKBOX1, AddEditPropSheet::OnKeepHistoryClick )
  EVT_RADIOBUTTON( ID_RADIOBUTTON, AddEditPropSheet::OnRadiobuttonSelected )
  EVT_DATE_CHANGED( ID_DATECTRL, AddEditPropSheet::OnExpDateChanged )
  EVT_RADIOBUTTON( ID_RADIOBUTTON1, AddEditPropSheet::OnRadiobuttonSelected )
  EVT_SPINCTRL( ID_SPINCTRL2, AddEditPropSheet::OnExpIntervalChanged )
  EVT_RADIOBUTTON( ID_RADIOBUTTON4, AddEditPropSheet::OnRadiobuttonSelected )
  EVT_RADIOBUTTON( ID_RADIOBUTTON2, AddEditPropSheet::OnPWPRBSelected )
  EVT_COMBOBOX( ID_POLICYLIST, AddEditPropSheet::OnPolicylistSelected )
  EVT_RADIOBUTTON( ID_RADIOBUTTON3, AddEditPropSheet::OnPWPRBSelected )
  EVT_CHECKBOX( ID_CHECKBOX6, AddEditPropSheet::OnSymbolsCB )
  EVT_BUTTON( ID_RESET_SYMBOLS, AddEditPropSheet::OnResetSymbolsClick )
  EVT_CHECKBOX( ID_CHECKBOX8, AddEditPropSheet::OnPronouceableCBClick )
////@end AddEditPropSheet event table entries

  EVT_BUTTON( ID_BUTTON1,    AddEditPropSheet::OnClearPWHist )
END_EVENT_TABLE()

/*!
 * AddEditPropSheet constructors
 */

AddEditPropSheet::AddEditPropSheet(wxWindow* parent, PWScore &core,
                                   AddOrEdit type, const CItemData *item, UIInterFace* ui,
                                   const wxString& selectedGroup,
                                   bool isNote,
                                   bool convertingNoteToEntry,
                                   wxWindowID id, const wxString& caption,
                                   const wxPoint& pos, const wxSize& size,
                                   long style)
: m_core(core), m_ui(ui), m_selectedGroup(selectedGroup), m_type(type),
  m_isNote(false), m_convertingNoteToEntry(false)
{
  if (item != NULL) {
    m_item = *item; // copy existing item to display values
    m_convertingNoteToEntry = (m_item.IsNote() && convertingNoteToEntry);
    m_isNote = m_item.IsNote() && !m_convertingNoteToEntry;
  } else {
    m_item.CreateUUID(); // We're adding a new entry or note
    m_isNote = isNote;
    if (m_isNote) {
      m_item.SetNote(true);
    }
  }
  Init();
  wxString dlgTitle;
  if (caption == SYMBOL_AUTOPROPSHEET_TITLE) {
    if (m_convertingNoteToEntry) {
      dlgTitle = _("Convert Note to Entry");
    } else if (m_isNote) {
      switch(m_type) {
        case ADD:
          dlgTitle = _("Add Note");
          break;
        case EDIT:
          dlgTitle = _("Edit Note");
          break;
        case VIEW:
          dlgTitle = _("View Note");
          break;
        default:
          dlgTitle = caption;
          break;
      }
    } else {
      switch(m_type) {
        case ADD:
          dlgTitle = SYMBOL_ADDPROPSHEET_TITLE;
          break;
        case EDIT:
          dlgTitle = SYMBOL_EDITPROPSHEET_TITLE;
          break;
        case VIEW:
          dlgTitle = SYMBOL_VIEWPROPSHEET_TITLE;
          break;
        default:
          dlgTitle = caption;
          break;
      }
    }
  } else {
    dlgTitle = caption;
  }
  Create(parent, id, dlgTitle, pos, size, style);
}

/*!
 * AddEditPropSheet creator
 */

bool AddEditPropSheet::Create( wxWindow* parent, wxWindowID id, const wxString& caption, const wxPoint& pos, const wxSize& size, long style )
{
////@begin AddEditPropSheet creation
  SetExtraStyle(wxWS_EX_VALIDATE_RECURSIVELY|wxWS_EX_BLOCK_EVENTS);
  wxPropertySheetDialog::Create( parent, id, caption, pos, size, style );
  int flags = (m_type == VIEW) ? (wxCLOSE|wxHELP) : (wxOK|wxCANCEL|wxHELP);
  CreateButtons(flags);
  CreateControls();
  LayoutDialog();
  RestoreDialogSize();
  Centre();
////@end AddEditPropSheet creation
  ItemFieldsToPropSheet();
  return true;
}

/*!
 * AddEditPropSheet destructor
 */

AddEditPropSheet::~AddEditPropSheet()
{
  m_TotpTimer.Stop();
  SaveDialogSize();
////@begin AddEditPropSheet destruction
////@end AddEditPropSheet destruction
}


/*!
 * Member initialisation
 */

void AddEditPropSheet::Init()
{
////@begin AddEditPropSheet member initialisation
  m_XTimeInt = 0;
  m_isNotesHidden = !PWSprefs::GetInstance()->GetPref(PWSprefs::ShowNotesDefault);
  m_BasicPanel = NULL;
  m_BasicFGSizer = NULL;
  m_groupCtrl = NULL;
  m_UsernameCtrl = NULL;
  m_PasswordCtrl = NULL;
  m_ShowHideCtrl = NULL;
  m_Password2Ctrl = NULL;
  m_PassphraseBtn = NULL;
  m_TwoFactorKeyCtrl = NULL;
  m_ViewTotpBtn = NULL;
  m_CopyTotpBtn = NULL;
  m_TotpQrBtn = NULL;
  m_TotpCodeLabel = NULL;
  m_isTotpKeyHidden = false;
  m_isNotesMono = PWSprefs::GetInstance()->GetPref(PWSprefs::NotesMonospace);
  m_savedSize = wxDefaultSize;
  m_TotpTimer.SetOwner(this, ID_TOTP_TIMER);
  m_NotesMonoBtn = NULL;
  m_noteTX = NULL;
  m_DCAcomboBox = NULL;
  m_SDCAcomboBox = NULL;
  m_MaxPWHistCtrl = NULL;
  m_PWHgrid = NULL;
  m_OnRB = NULL;
  m_ExpDate = NULL;
  m_InRB = NULL;
  m_ExpTimeCtrl = NULL;
  m_RecurringCtrl = NULL;
  m_NeverRB = NULL;
  m_defPWPRB = NULL;
  m_cbxPolicyNames = NULL;
  m_ourPWPRB = NULL;
  m_pwpLenCtrl = NULL;
  m_pwMinsGSzr = NULL;
  m_pwpUseLowerCtrl = NULL;
  m_pwpUseUpperCtrl = NULL;
  m_pwpUseDigitsCtrl = NULL;
  m_pwpSymCtrl = NULL;
  m_ownsymbols = NULL;
  m_pwpPronounceCtrl = NULL;
  m_attListCtrl = nullptr;
  m_attAddBtn = nullptr;
  m_attRefreshBtn = nullptr;
  m_attSaveBtn = nullptr;
  m_attPreviewBtn = nullptr;
  m_attCopyHashesBtn = nullptr;
  m_attRemoveBtn = nullptr;
  m_attDetailsLabel = nullptr;
  m_attachmentsModified = false;
  m_attachmentsPageIdx = static_cast<size_t>(-1);
////@end AddEditPropSheet member initialisation
}

class PolicyValidator : public MultiCheckboxValidator
{
public:
  PolicyValidator(int rbID, int ids[], size_t num,
      const wxString& msg, const wxString& title)
    : MultiCheckboxValidator(ids, num, msg, title), m_rbID(rbID) {}
  PolicyValidator(const PolicyValidator &other)
    : MultiCheckboxValidator(other), m_rbID(other.m_rbID) {}
  ~PolicyValidator() {}

  wxObject* Clone() const {return new PolicyValidator(m_rbID, m_ids, m_count, m_msg, m_title);}
  bool Validate(wxWindow* parent) {
    wxWindow* win = GetWindow()->FindWindow(m_rbID);
    if (win && win->IsEnabled()) {
      wxRadioButton* rb = wxDynamicCast(win, wxRadioButton);
      if (rb && rb->GetValue()) {
  return true;
      }
    }
    return MultiCheckboxValidator::Validate(parent);
  }
private:
  int m_rbID;
};

/*!
 * Control creation for AddEditPropSheet
 */

void AddEditPropSheet::CreateControls()
{
////@begin AddEditPropSheet content construction

  m_BasicPanel = new wxPanel( GetBookCtrl(), ID_PANEL_BASIC, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer3 = new wxBoxSizer(wxVERTICAL);
  m_BasicPanel->SetSizer(itemBoxSizer3);

  wxString introText;
  if (m_convertingNoteToEntry) {
    introText = _("Set a password (and any optional fields) below to convert this note into a\nstandard entry.");
  } else if (m_isNote) {
    introText = _("To add or edit a secure note, fill in a title and your notes below.\nA title is required; no password is needed.");
  } else {
    introText = _("To add a new entry, simply fill in the fields below. At least a title and a\npassword are required. If you have set a default username, it will appear in the\nusername field.");
  }
  wxStaticText* itemStaticText4 = new wxStaticText( m_BasicPanel, wxID_STATIC, introText, wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer3->Add(itemStaticText4, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

  m_BasicFGSizer = new wxFlexGridSizer(0, 3, 0, 0);
  m_BasicFGSizer->AddGrowableCol(1);

  itemBoxSizer3->Add(m_BasicFGSizer, 0, wxALIGN_LEFT|wxALL|wxEXPAND, 5);
  wxStaticText* itemStaticText6 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("Group:"), wxDefaultPosition, wxDefaultSize, 0 );
  m_BasicFGSizer->Add(itemStaticText6, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxArrayString m_groupCtrlStrings;
  m_groupCtrl = new wxComboBox( m_BasicPanel, ID_COMBOBOX1, wxEmptyString, wxDefaultPosition, wxDefaultSize, m_groupCtrlStrings, wxCB_DROPDOWN );
  m_BasicFGSizer->Add(m_groupCtrl, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_BasicFGSizer->Add(10, 13, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText9 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("Title:"), wxDefaultPosition, wxDefaultSize, 0 );
  m_BasicFGSizer->Add(itemStaticText9, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxTextCtrl* itemTextCtrl10 = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL5, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
  m_BasicFGSizer->Add(itemTextCtrl10, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_BasicFGSizer->Add(10, 13, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  if (!m_isNote) {
    wxStaticText* itemStaticText12 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("Username:"), wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemStaticText12, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_UsernameCtrl = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL1, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(m_UsernameCtrl , 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_BasicFGSizer->Add(10, 13, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticText* itemStaticText15 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("Password:"), wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemStaticText15, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_PasswordCtrl = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL2, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(m_PasswordCtrl, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizer17 = new wxBoxSizer(wxHORIZONTAL);
    m_BasicFGSizer->Add(itemBoxSizer17, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 0);
    itemBoxSizer17->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_ShowHideCtrl = new wxButton( m_BasicPanel, ID_BUTTON2, _("&Hide"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer17->Add(m_ShowHideCtrl, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);

    itemBoxSizer17->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxButton* itemButton21 = new wxButton( m_BasicPanel, ID_BUTTON3, _("&Generate"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer17->Add(itemButton21, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);

    wxStaticText* itemStaticText22 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("Confirm:"), wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemStaticText22, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_Password2Ctrl = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL3, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD );
    m_BasicFGSizer->Add(m_Password2Ctrl, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizerPassphrase = new wxBoxSizer(wxHORIZONTAL);
    m_BasicFGSizer->Add(itemBoxSizerPassphrase, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);
    itemBoxSizerPassphrase->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
    m_PassphraseBtn = new wxButton( m_BasicPanel, ID_PASSPHRASE_BTN, _("&Passphrase..."), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizerPassphrase->Add(m_PassphraseBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);
  }

  wxStaticText* itemStaticText25 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("URL:"), wxDefaultPosition, wxDefaultSize, 0 );
  m_BasicFGSizer->Add(itemStaticText25, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxTextCtrl* itemTextCtrl26 = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL4, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
  m_BasicFGSizer->Add(itemTextCtrl26, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxBoxSizer* itemBoxSizer27 = new wxBoxSizer(wxHORIZONTAL);
  m_BasicFGSizer->Add(itemBoxSizer27, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);
  itemBoxSizer27->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton29 = new wxButton( m_BasicPanel, ID_GO_BTN, _("Go"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer27->Add(itemButton29, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);

  wxTextCtrl* itemTextCtrl31 = NULL;
  if (!m_isNote) {
    wxStaticText* itemStaticText30 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("email:"), wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemStaticText30, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemTextCtrl31 = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL20, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemTextCtrl31, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizer32 = new wxBoxSizer(wxHORIZONTAL);
    m_BasicFGSizer->Add(itemBoxSizer32, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);
    itemBoxSizer32->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxButton* itemButton34 = new wxButton( m_BasicPanel, ID_SEND_BTN, _("Send"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer32->Add(itemButton34, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);

    wxStaticText* itemStaticTextTotpKey = new wxStaticText( m_BasicPanel, wxID_STATIC, _("TOTP Key (Base32):"), wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemStaticTextTotpKey, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_TwoFactorKeyCtrl = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL_TOTP, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(m_TwoFactorKeyCtrl, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizerTotpKey = new wxBoxSizer(wxHORIZONTAL);
    m_BasicFGSizer->Add(itemBoxSizerTotpKey, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);
    itemBoxSizerTotpKey->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_ViewTotpBtn = new wxButton( m_BasicPanel, ID_VIEW_TOTP_BTN, _("View"), wxDefaultPosition, wxDefaultSize, 0 );
    m_ViewTotpBtn->Enable(false);
    itemBoxSizerTotpKey->Add(m_ViewTotpBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);

    wxStaticText* itemStaticTextTotpCode = new wxStaticText( m_BasicPanel, wxID_STATIC, _("TOTP Code:"), wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(itemStaticTextTotpCode, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_TotpCodeLabel = new wxStaticText( m_BasicPanel, wxID_STATIC, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    m_BasicFGSizer->Add(m_TotpCodeLabel, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizerTotpCode = new wxBoxSizer(wxHORIZONTAL);
    m_BasicFGSizer->Add(itemBoxSizerTotpCode, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);
    itemBoxSizerTotpCode->Add(10, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_CopyTotpBtn = new wxButton( m_BasicPanel, ID_COPY_TOTP_BTN, _("Copy TOTP"), wxDefaultPosition, wxDefaultSize, 0 );
    m_CopyTotpBtn->Enable(false);
    itemBoxSizerTotpCode->Add(m_CopyTotpBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);
    if (HasQRCode()) {
      itemBoxSizerTotpCode->Add(6, 13, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);
      m_TotpQrBtn = new wxButton( m_BasicPanel, ID_TOTP_QR_BTN, _("QR Code"), wxDefaultPosition, wxDefaultSize, 0 );
      m_TotpQrBtn->Enable(false);
      itemBoxSizerTotpCode->Add(m_TotpQrBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);
    }
  }

  wxBoxSizer* itemBoxSizer35 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer3->Add(itemBoxSizer35, 1, wxGROW|wxALL, 5);
  wxBoxSizer* notesLeftSizer = new wxBoxSizer(wxVERTICAL);
  itemBoxSizer35->Add(notesLeftSizer, 0, wxALIGN_TOP|wxALL, 5);
  wxStaticText* itemStaticText36 = new wxStaticText( m_BasicPanel, wxID_STATIC, _("Notes:"), wxDefaultPosition, wxDefaultSize, 0 );
  notesLeftSizer->Add(itemStaticText36, 0, wxALIGN_LEFT|wxBOTTOM, 6);
  m_NotesMonoBtn = new wxToggleButton( m_BasicPanel, ID_NOTES_MONO_BTN, _("Mono"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT );
  m_NotesMonoBtn->SetToolTip(_("Toggle between normal and monospace font for Notes"));
  m_NotesMonoBtn->SetValue(m_isNotesMono);
  notesLeftSizer->Add(m_NotesMonoBtn, 0, wxALIGN_LEFT, 0);

  const int notesInitH = m_isNote ? 120 : 50;
  m_noteTX = new wxTextCtrl( m_BasicPanel, ID_TEXTCTRL7, wxEmptyString, wxDefaultPosition, wxSize(-1, m_BasicPanel->ConvertDialogToPixels(wxSize(-1, notesInitH)).y), wxTE_MULTILINE );
  m_defaultNotesFont = m_noteTX->GetFont();
  ApplyNotesFont();
  itemBoxSizer35->Add(m_noteTX, 5, wxGROW|wxALL, 3);

  GetBookCtrl()->AddPage(m_BasicPanel, _("Basic"));

  wxTextCtrl* itemTextCtrl42 = NULL;
  wxTextCtrl* itemTextCtrl44 = NULL;
  wxCheckBox* itemCheckBox51 = NULL;
  if (!m_isNote) {
    wxPanel* itemPanel38 = new wxPanel( GetBookCtrl(), ID_PANEL_ADDITIONAL, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
    wxBoxSizer* itemBoxSizer39 = new wxBoxSizer(wxVERTICAL);
    itemPanel38->SetSizer(itemBoxSizer39);

    wxFlexGridSizer* itemFlexGridSizer40 = new wxFlexGridSizer(0, 2, 0, 0);
    itemBoxSizer39->Add(itemFlexGridSizer40, 0, wxGROW|wxALL, 5);
    wxStaticText* itemStaticText41 = new wxStaticText( itemPanel38, wxID_STATIC, _("Autotype:"), wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer40->Add(itemStaticText41, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemTextCtrl42 = new wxTextCtrl( itemPanel38, ID_TEXTCTRL6, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer40->Add(itemTextCtrl42, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticText* itemStaticText43 = new wxStaticText( itemPanel38, wxID_STATIC, _("Run Cmd:"), wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer40->Add(itemStaticText43, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemTextCtrl44 = new wxTextCtrl( itemPanel38, ID_TEXTCTRL8, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer40->Add(itemTextCtrl44, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticText* itemStaticText45 = new wxStaticText( itemPanel38, wxID_STATIC, _("Double-Click\nAction:"), wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer40->Add(itemStaticText45, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxArrayString m_DCAcomboBoxStrings;
    m_DCAcomboBoxStrings.Add(_("Auto Type"));
    m_DCAcomboBoxStrings.Add(_("Browse"));
    m_DCAcomboBoxStrings.Add(_("Browse + Auto Type"));
    m_DCAcomboBoxStrings.Add(_("Copy Notes"));
    m_DCAcomboBoxStrings.Add(_("Copy Password"));
    m_DCAcomboBoxStrings.Add(_("Copy Password + Minimize"));
    m_DCAcomboBoxStrings.Add(_("Copy Username"));
    m_DCAcomboBoxStrings.Add(_("Edit/View Entry"));
    m_DCAcomboBoxStrings.Add(_("Execute Run command"));
    m_DCAcomboBox = new wxComboBox( itemPanel38, ID_COMBOBOX, wxEmptyString, wxDefaultPosition, wxDefaultSize, m_DCAcomboBoxStrings, wxCB_READONLY );
    itemFlexGridSizer40->Add(m_DCAcomboBox, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticText* itemStaticText47 = new wxStaticText( itemPanel38, wxID_STATIC, _("Shift-Double-Click\nAction:"), wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer40->Add(itemStaticText47, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxArrayString m_SDCAcomboBoxStrings;
    m_SDCAcomboBoxStrings.Add(_("Auto Type"));
    m_SDCAcomboBoxStrings.Add(_("Browse"));
    m_SDCAcomboBoxStrings.Add(_("Browse + Auto Type"));
    m_SDCAcomboBoxStrings.Add(_("Copy Notes"));
    m_SDCAcomboBoxStrings.Add(_("Copy Password"));
    m_SDCAcomboBoxStrings.Add(_("Copy Password + Minimize"));
    m_SDCAcomboBoxStrings.Add(_("Copy Username"));
    m_SDCAcomboBoxStrings.Add(_("Edit/View Entry"));
    m_SDCAcomboBoxStrings.Add(_("Execute Run command"));
    m_SDCAcomboBox = new wxComboBox( itemPanel38, ID_COMBOBOX2, wxEmptyString, wxDefaultPosition, wxDefaultSize, m_SDCAcomboBoxStrings, wxCB_READONLY );
    itemFlexGridSizer40->Add(m_SDCAcomboBox, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticBox* itemStaticBoxSizer49Static = new wxStaticBox(itemPanel38, wxID_ANY, _("Password History"));
    wxStaticBoxSizer* itemStaticBoxSizer49 = new wxStaticBoxSizer(itemStaticBoxSizer49Static, wxVERTICAL);
    itemBoxSizer39->Add(itemStaticBoxSizer49, 0, wxGROW|wxALL, 5);
    wxBoxSizer* itemBoxSizer50 = new wxBoxSizer(wxHORIZONTAL);
    itemStaticBoxSizer49->Add(itemBoxSizer50, 0, wxGROW|wxALL, 5);
    itemCheckBox51 = new wxCheckBox( itemPanel38, ID_CHECKBOX1, _("Keep"), wxDefaultPosition, wxDefaultSize, 0 );
    itemCheckBox51->SetValue(false);
    itemBoxSizer50->Add(itemCheckBox51, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_MaxPWHistCtrl = new wxSpinCtrl( itemPanel38, ID_SPINCTRL, _T("0"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 100, 0 );
    itemBoxSizer50->Add(m_MaxPWHistCtrl, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticText* itemStaticText53 = new wxStaticText( itemPanel38, wxID_STATIC, _("last passwords"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer50->Add(itemStaticText53, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_PWHgrid = new wxGrid( itemPanel38, ID_GRID, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxHSCROLL|wxVSCROLL );
    m_PWHgrid->SetDefaultColSize(150);
    m_PWHgrid->SetDefaultRowSize(25);
    m_PWHgrid->SetColLabelSize(25);
    m_PWHgrid->SetRowLabelSize(0);
    m_PWHgrid->CreateGrid(5, 2, wxGrid::wxGridSelectRows);
    itemStaticBoxSizer49->Add(m_PWHgrid, 0, wxGROW|wxALL, 5);

    wxBoxSizer* itemBoxSizer55 = new wxBoxSizer(wxHORIZONTAL);
    itemStaticBoxSizer49->Add(itemBoxSizer55, 0, wxGROW|wxALL, 5);
    wxButton* itemButton56 = new wxButton( itemPanel38, ID_BUTTON1, _("Clear History"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer55->Add(itemButton56, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemBoxSizer55->Add(10, 13, 10, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxButton* itemButton58 = new wxButton( itemPanel38, ID_BUTTON4, _("Copy All"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer55->Add(itemButton58, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    GetBookCtrl()->AddPage(itemPanel38, _("Additional"));
  }

  wxPanel* itemPanel59 = new wxPanel( GetBookCtrl(), ID_PANEL_DTIME, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
  wxBoxSizer* itemBoxSizer60 = new wxBoxSizer(wxVERTICAL);
  itemPanel59->SetSizer(itemBoxSizer60);

  wxStaticText* itemStaticText76 = NULL;
  if (!m_isNote) {
    wxStaticBox* itemStaticBoxSizer61Static = new wxStaticBox(itemPanel59, wxID_ANY, _("Password Expiry"));
    wxStaticBoxSizer* itemStaticBoxSizer61 = new wxStaticBoxSizer(itemStaticBoxSizer61Static, wxVERTICAL);
    itemBoxSizer60->Add(itemStaticBoxSizer61, 0, wxGROW|wxALL, 5);
    wxBoxSizer* itemBoxSizer62 = new wxBoxSizer(wxVERTICAL);
    itemStaticBoxSizer61->Add(itemBoxSizer62, 0, wxGROW|wxALL, 5);
    wxFlexGridSizer* itemFlexGridSizer63 = new wxFlexGridSizer(0, 3, 0, 0);
    itemBoxSizer62->Add(itemFlexGridSizer63, 0, wxGROW|wxALL, 5);
    m_OnRB = new wxRadioButton( itemPanel59, ID_RADIOBUTTON, _("On"), wxDefaultPosition, wxDefaultSize, 0 );
    m_OnRB->SetValue(false);
    itemFlexGridSizer63->Add(m_OnRB, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_ExpDate = new wxDatePickerCtrl( itemPanel59, ID_DATECTRL, wxDateTime(), wxDefaultPosition, wxDefaultSize, wxDP_DEFAULT );
    itemFlexGridSizer63->Add(m_ExpDate, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemFlexGridSizer63->Add(10, 13, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_InRB = new wxRadioButton( itemPanel59, ID_RADIOBUTTON1, _("In"), wxDefaultPosition, wxDefaultSize, 0 );
    m_InRB->SetValue(false);
    itemFlexGridSizer63->Add(m_InRB, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizer68 = new wxBoxSizer(wxHORIZONTAL);
    itemFlexGridSizer63->Add(itemBoxSizer68, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 0);
    m_ExpTimeCtrl = new wxSpinCtrl( itemPanel59, ID_SPINCTRL2, _T("90"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 3650, 90 );
    itemBoxSizer68->Add(m_ExpTimeCtrl, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxStaticText* itemStaticText70 = new wxStaticText( itemPanel59, wxID_STATIC, _("days"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer68->Add(itemStaticText70, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_RecurringCtrl = new wxCheckBox( itemPanel59, ID_CHECKBOX2, _("Recurring"), wxDefaultPosition, wxDefaultSize, 0 );
    m_RecurringCtrl->SetValue(false);
    itemFlexGridSizer63->Add(m_RecurringCtrl, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizer72 = new wxBoxSizer(wxHORIZONTAL);
    itemBoxSizer62->Add(itemBoxSizer72, 0, wxALIGN_LEFT|wxLEFT|wxRIGHT|wxBOTTOM, 5);
    m_NeverRB = new wxRadioButton( itemPanel59, ID_RADIOBUTTON4, _("Never"), wxDefaultPosition, wxDefaultSize, 0 );
    m_NeverRB->SetValue(false);
    itemBoxSizer72->Add(m_NeverRB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxBoxSizer* itemBoxSizer74 = new wxBoxSizer(wxHORIZONTAL);
    itemBoxSizer62->Add(itemBoxSizer74, 0, wxGROW|wxALL, 5);
    wxStaticText* itemStaticText75 = new wxStaticText( itemPanel59, wxID_STATIC, _("Original Value:"), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer74->Add(itemStaticText75, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemStaticText76 = new wxStaticText( itemPanel59, wxID_STATIC, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer74->Add(itemStaticText76, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  }

  wxStaticBox* itemStaticBoxSizer77Static = new wxStaticBox(itemPanel59, wxID_ANY, _("Statistics"));
  wxStaticBoxSizer* itemStaticBoxSizer77 = new wxStaticBoxSizer(itemStaticBoxSizer77Static, wxVERTICAL);
  itemBoxSizer60->Add(itemStaticBoxSizer77, 0, wxGROW|wxALL, 5);
  wxFlexGridSizer* itemFlexGridSizer78 = new wxFlexGridSizer(0, 2, 0, 0);
  itemStaticBoxSizer77->Add(itemFlexGridSizer78, 0, wxALIGN_LEFT|wxALL, 5);
  wxStaticText* itemStaticText79 = new wxStaticText( itemPanel59, wxID_STATIC, _("Created on:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemFlexGridSizer78->Add(itemStaticText79, 0, wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText80 = new wxStaticText( itemPanel59, wxID_STATIC, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
  itemFlexGridSizer78->Add(itemStaticText80, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText82 = NULL;
  if (!m_isNote) {
    wxStaticText* itemStaticText81 = new wxStaticText( itemPanel59, wxID_STATIC, _("Password last changed on:"), wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer78->Add(itemStaticText81, 0, wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemStaticText82 = new wxStaticText( itemPanel59, wxID_STATIC, _("Static text"), wxDefaultPosition, wxDefaultSize, 0 );
    itemFlexGridSizer78->Add(itemStaticText82, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);
  }

  wxStaticText* itemStaticText83 = new wxStaticText( itemPanel59, wxID_STATIC, _("Last accessed on:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemFlexGridSizer78->Add(itemStaticText83, 0, wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText84 = new wxStaticText( itemPanel59, wxID_STATIC, _("N/A"), wxDefaultPosition, wxDefaultSize, 0 );
  itemFlexGridSizer78->Add(itemStaticText84, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText85 = new wxStaticText( itemPanel59, wxID_STATIC, _("Any field last changed on:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemFlexGridSizer78->Add(itemStaticText85, 0, wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticText* itemStaticText86 = new wxStaticText( itemPanel59, wxID_STATIC, _("Static text"), wxDefaultPosition, wxDefaultSize, 0 );
  itemFlexGridSizer78->Add(itemStaticText86, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  GetBookCtrl()->AddPage(itemPanel59, _("Dates and Times"));

  if (!m_isNote) {
    wxPanel* itemPanel87 = new wxPanel( GetBookCtrl(), ID_PANEL_PPOLICY, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxHSCROLL|wxTAB_TRAVERSAL );
    wxStaticBox* itemStaticBoxSizer88Static = new wxStaticBox(itemPanel87, wxID_ANY, _("Random password generation rules"));
    wxStaticBoxSizer* itemStaticBoxSizer88 = new wxStaticBoxSizer(itemStaticBoxSizer88Static, wxVERTICAL);
    itemPanel87->SetSizer(itemStaticBoxSizer88);

    wxBoxSizer* itemBoxSizer89 = new wxBoxSizer(wxHORIZONTAL);
    itemStaticBoxSizer88->Add(itemBoxSizer89, 0, wxGROW|wxALL, 0);
    m_defPWPRB = new wxRadioButton( itemPanel87, ID_RADIOBUTTON2, _("Use Database Policy"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP );
    m_defPWPRB->SetValue(false);
    itemBoxSizer89->Add(m_defPWPRB, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    itemBoxSizer89->Add(10, 13, 1, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    wxArrayString m_cbxPolicyNamesStrings;
    m_cbxPolicyNames = new wxComboBox( itemPanel87, ID_POLICYLIST, wxEmptyString, wxDefaultPosition, wxDefaultSize, m_cbxPolicyNamesStrings, wxCB_READONLY );
    itemBoxSizer89->Add(m_cbxPolicyNames, 0, wxALIGN_TOP|wxALL, 5);

    m_ourPWPRB = new wxRadioButton( itemPanel87, ID_RADIOBUTTON3, _("Use the policy below:"), wxDefaultPosition, wxDefaultSize, 0 );
    m_ourPWPRB->SetValue(false);
    itemStaticBoxSizer88->Add(m_ourPWPRB, 0, wxALIGN_LEFT|wxALL, 5);

    wxStaticLine* itemStaticLine94 = new wxStaticLine( itemPanel87, wxID_STATIC, wxDefaultPosition, wxDefaultSize, wxLI_HORIZONTAL );
    itemStaticBoxSizer88->Add(itemStaticLine94, 0, wxGROW|wxALL, 5);

    wxBoxSizer* itemBoxSizer95 = new wxBoxSizer(wxHORIZONTAL);
    itemStaticBoxSizer88->Add(itemBoxSizer95, 0, wxALIGN_LEFT|wxALL, 5);
    wxStaticText* itemStaticText96 = new wxStaticText( itemPanel87, wxID_STATIC, _("Password length: "), wxDefaultPosition, wxDefaultSize, 0 );
    itemBoxSizer95->Add(itemStaticText96, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_pwpLenCtrl = new wxSpinCtrl( itemPanel87, ID_SPINCTRL3, _T("12"), wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 4, 1024, 12 );
    itemBoxSizer95->Add(m_pwpLenCtrl, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

    m_pwMinsGSzr = new wxGridSizer(0, 2, 0, 0);
    itemStaticBoxSizer88->Add(m_pwMinsGSzr, 0, wxALIGN_LEFT|wxALL, 5);
    m_pwpUseLowerCtrl = new wxCheckBox( itemPanel87, ID_CHECKBOX3, _("Use lowercase letters"), wxDefaultPosition, wxDefaultSize, 0 );
    m_pwpUseLowerCtrl->SetValue(false);
    m_pwMinsGSzr->Add(m_pwpUseLowerCtrl, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_pwpUseUpperCtrl = new wxCheckBox( itemPanel87, ID_CHECKBOX4, _("Use UPPERCASE letters"), wxDefaultPosition, wxDefaultSize, 0 );
    m_pwpUseUpperCtrl->SetValue(false);
    m_pwMinsGSzr->Add(m_pwpUseUpperCtrl, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_pwpUseDigitsCtrl = new wxCheckBox( itemPanel87, ID_CHECKBOX5, _("Use digits"), wxDefaultPosition, wxDefaultSize, 0 );
    m_pwpUseDigitsCtrl->SetValue(false);
    m_pwMinsGSzr->Add(m_pwpUseDigitsCtrl, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_pwpSymCtrl = new wxCheckBox( itemPanel87, ID_CHECKBOX6, _("Use symbols (i.e., ., %, $, etc.)"), wxDefaultPosition, wxDefaultSize, 0 );
    m_pwpSymCtrl->SetValue(false);
    m_pwMinsGSzr->Add(m_pwpSymCtrl, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_ownsymbols = new wxTextCtrl( itemPanel87, IDC_OWNSYMBOLS, wxEmptyString, wxDefaultPosition, wxSize(itemPanel87->ConvertDialogToPixels(wxSize(120, -1)).x, -1), 0 );
    m_pwMinsGSzr->Add(m_ownsymbols, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    wxButton* itemButton120 = new wxButton( itemPanel87, ID_RESET_SYMBOLS, _("Reset"), wxDefaultPosition, wxDefaultSize, 0 );
    m_pwMinsGSzr->Add(itemButton120, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_pwMinsGSzr->Add(10, 13, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_pwpPronounceCtrl = new wxCheckBox( itemPanel87, ID_CHECKBOX8, _("Generate pronounceable passwords"), wxDefaultPosition, wxDefaultSize, 0 );
    m_pwpPronounceCtrl->SetValue(false);
    m_pwMinsGSzr->Add(m_pwpPronounceCtrl, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    m_pwMinsGSzr->Add(10, 13, 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL|wxALL, 0);

    GetBookCtrl()->AddPage(itemPanel87, _("Password Policy"));
  }

  // Attachments page (available for both Entries and Secure Notes)
  {
    wxPanel* attPanel = new wxPanel( GetBookCtrl(), ID_PANEL_ATTACHMENTS, wxDefaultPosition, wxDefaultSize, wxSUNKEN_BORDER|wxTAB_TRAVERSAL );
    wxBoxSizer* attSizer = new wxBoxSizer(wxVERTICAL);
    attPanel->SetSizer(attSizer);

    m_attListCtrl = new wxListCtrl( attPanel, ID_ATT_LIST, wxDefaultPosition, FromDIP(wxSize(-1, 180)),
                                    wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SUNKEN );
    m_attListCtrl->InsertColumn(0, _("Filename"), wxLIST_FORMAT_LEFT);
    m_attListCtrl->InsertColumn(1, _("Size"), wxLIST_FORMAT_RIGHT);
    m_attListCtrl->InsertColumn(2, _("Text Metrics"), wxLIST_FORMAT_LEFT);
    m_attListCtrl->InsertColumn(3, _("Hashes"), wxLIST_FORMAT_LEFT);
    m_attListCtrl->InsertColumn(4, _("Source Path"), wxLIST_FORMAT_LEFT);
    RestoreAttachmentColumnWidths();
    attSizer->Add(m_attListCtrl, 1, wxEXPAND | wxALL, 6);

    wxBoxSizer* attBtnSizer = new wxBoxSizer(wxHORIZONTAL);
    m_attAddBtn = new wxButton( attPanel, ID_ATT_ADD_BTN, _("Add File..."), wxDefaultPosition, wxDefaultSize, 0 );
    attBtnSizer->Add(m_attAddBtn, 0, wxRIGHT, 6);
    m_attRefreshBtn = new wxButton( attPanel, ID_ATT_REFRESH_BTN, _("Refresh from Disk"), wxDefaultPosition, wxDefaultSize, 0 );
    m_attRefreshBtn->SetToolTip(_("Reload selected attachment from its original file path on disk and review differences"));
    attBtnSizer->Add(m_attRefreshBtn, 0, wxRIGHT, 6);
    m_attSaveBtn = new wxButton( attPanel, ID_ATT_SAVE_BTN, _("Save As..."), wxDefaultPosition, wxDefaultSize, 0 );
    attBtnSizer->Add(m_attSaveBtn, 0, wxRIGHT, 6);
    m_attPreviewBtn = new wxButton( attPanel, ID_ATT_PREVIEW_BTN, _("Preview Text"), wxDefaultPosition, wxDefaultSize, 0 );
    attBtnSizer->Add(m_attPreviewBtn, 0, wxRIGHT, 6);
    m_attCopyHashesBtn = new wxButton( attPanel, ID_ATT_COPY_HASHES_BTN, _("Copy Hashes"), wxDefaultPosition, wxDefaultSize, 0 );
    attBtnSizer->Add(m_attCopyHashesBtn, 0, wxRIGHT, 6);
    attBtnSizer->AddStretchSpacer(1);
    m_attRemoveBtn = new wxButton( attPanel, ID_ATT_REMOVE_BTN, _("Remove"), wxDefaultPosition, wxDefaultSize, 0 );
    attBtnSizer->Add(m_attRemoveBtn, 0, 0, 0);
    attSizer->Add(attBtnSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    m_attDetailsLabel = new wxStaticText( attPanel, wxID_STATIC, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
    wxFont monoSmall(wxFontInfo(8).Family(wxFONTFAMILY_TELETYPE));
    m_attDetailsLabel->SetFont(monoSmall);
    attSizer->Add(m_attDetailsLabel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    m_attachmentsPageIdx = GetBookCtrl()->GetPageCount();
    GetBookCtrl()->AddPage(attPanel, _("Attachments"));
  }

  // Set validators
  itemTextCtrl10->SetValidator( wxGenericValidator(& m_title) );
  itemTextCtrl26->SetValidator( wxGenericValidator(& m_url) );
  m_noteTX->SetValidator( wxGenericValidator(& m_notes) );
  itemStaticText80->SetValidator( wxGenericValidator(& m_CTime) );
  itemStaticText84->SetValidator( wxGenericValidator(& m_ATime) );
  itemStaticText86->SetValidator( wxGenericValidator(& m_RMTime) );
  if (!m_isNote) {
    m_UsernameCtrl->SetValidator( wxGenericValidator(& m_user) );
    itemTextCtrl31->SetValidator( wxGenericValidator(& m_email) );
    itemTextCtrl42->SetValidator( wxGenericValidator(& m_autotype) );
    itemTextCtrl44->SetValidator( wxGenericValidator(& m_runcmd) );
    itemCheckBox51->SetValidator( wxGenericValidator(& m_keepPWHist) );
    m_MaxPWHistCtrl->SetValidator( wxGenericValidator(& m_maxPWHist) );
    m_ExpTimeCtrl->SetValidator( wxGenericValidator(& m_XTimeInt) );
    m_RecurringCtrl->SetValidator( wxGenericValidator(& m_Recurring) );
    itemStaticText76->SetValidator( wxGenericValidator(& m_CurXTime) );
    itemStaticText82->SetValidator( wxGenericValidator(& m_PMTime) );
    m_ownsymbols->SetValidator( wxGenericValidator(& m_symbols) );
  }
  // Connect events and objects
  m_noteTX->Connect(ID_TEXTCTRL7, wxEVT_SET_FOCUS, wxFocusEventHandler(AddEditPropSheet::OnNoteSetFocus), NULL, this);
  if (!m_isNote && m_ownsymbols != NULL) {
    m_ownsymbols->Connect(IDC_OWNSYMBOLS, wxEVT_SET_FOCUS, wxFocusEventHandler(AddEditPropSheet::OnOwnSymSetFocus), NULL, this);
  }
////@end AddEditPropSheet content construction

  // Non-DialogBlock initializations:
  if (!m_isNote) {
    m_PWHgrid->SetColLabelValue(0, _("Set Date/Time"));
    m_PWHgrid->SetColLabelValue(1, _("Password"));

    // Setup symbols
    m_symbols = CPasswordCharPool::GetDefaultSymbols().c_str();
    m_ownsymbols->SetValue(m_symbols);
  }
}

/*!
 * Should we show tooltips?
 */

bool AddEditPropSheet::ShowToolTips()
{
  return true;
}

/*!
 * Get bitmap resources
 */

wxBitmap AddEditPropSheet::GetBitmapResource( const wxString& WXUNUSED(name) )
{
  // Bitmap retrieval
////@begin AddEditPropSheet bitmap retrieval
  return wxNullBitmap;
////@end AddEditPropSheet bitmap retrieval
}

/*!
 * Get icon resources
 */

wxIcon AddEditPropSheet::GetIconResource( const wxString& WXUNUSED(name) )
{
  // Icon retrieval
////@begin AddEditPropSheet icon retrieval
  return wxNullIcon;
////@end AddEditPropSheet icon retrieval
}

static void EnableSizerChildren(wxSizer *sizer, bool enable)
{
  wxSizerItemList items = sizer->GetChildren();
  wxSizerItemList::iterator iter;
  for (iter = items.begin(); iter != items.end(); iter++) {
    wxWindow *childW = (*iter)->GetWindow();
    if (childW != NULL)
      childW->Enable(enable);
    else { // if another sizer, recurse!
      wxSizer *childS = (*iter)->GetSizer();
      if (childS != NULL)
        EnableSizerChildren(childS, enable);
    }
  }
}

void AddEditPropSheet::UpdatePWPolicyControls(const PWPolicy& pwp)
{
  EnableSizerChildren(m_pwMinsGSzr, true);
  m_pwpLenCtrl->SetValue(pwp.length);
  m_pwpUseLowerCtrl->SetValue((pwp.flags & PWPolicy::UseLowercase) != 0);
  m_pwpUseUpperCtrl->SetValue((pwp.flags & PWPolicy::UseUppercase) != 0);
  m_pwpUseDigitsCtrl->SetValue((pwp.flags & PWPolicy::UseDigits) != 0);
  m_pwpSymCtrl->SetValue((pwp.flags & PWPolicy::UseSymbols) != 0);

  const bool bPronounceable = (pwp.flags & PWPolicy::MakePronounceable) != 0;
  m_pwpPronounceCtrl->SetValue(bPronounceable);

  ShowPWPSpinners(!bPronounceable);

  if (!pwp.symbols.empty()) {
    m_symbols = pwp.symbols.c_str();
  } else if (bPronounceable) {
    m_symbols = CPasswordCharPool::GetPronounceableSymbols().c_str();
  } else {
    m_symbols = CPasswordCharPool::GetDefaultSymbols().c_str();
  }
  if (m_ownsymbols != NULL) {
    m_ownsymbols->ChangeValue(m_symbols);
  }
}

void AddEditPropSheet::EnablePWPolicyControls(bool enable)
{
  const bool allowEdit = enable && (m_type != VIEW);
  m_pwpLenCtrl->Enable(allowEdit);
  EnableSizerChildren(m_pwMinsGSzr, allowEdit);
  if (allowEdit) {
    // Be more specific for character set controls
    bool useSyms = m_pwpSymCtrl->GetValue();
    m_ownsymbols->Enable(useSyms);
    wxWindow *resetBtn = FindWindow(ID_RESET_SYMBOLS);
    if (resetBtn != NULL)
      resetBtn->Enable(useSyms);
  }
}

struct newer {
  bool operator()(const PWHistEntry& first, const PWHistEntry& second) const {
    return first.changetttdate > second.changetttdate;
  }
};

void AddEditPropSheet::SetupDCAComboBoxes(wxComboBox *pcbox, short &iDCA, bool isShift)
{
static struct {short pv; wxString name;}
 dcaMapping[] =
   {{PWSprefs::DoubleClickAutoType, _("Auto Type")},
    {PWSprefs::DoubleClickBrowse, _("Browse")},
    {PWSprefs::DoubleClickBrowsePlus, _("Browse + Auto Type")},
    {PWSprefs::DoubleClickCopyNotes, _("Copy Notes")},
    {PWSprefs::DoubleClickCopyPassword, _("Copy Password")},
    {PWSprefs::DoubleClickCopyPasswordMinimize, _("Copy Password + Minimize")},
    {PWSprefs::DoubleClickCopyUsername, _("Copy Username")},
    {PWSprefs::DoubleClickViewEdit, _("Edit/View Entry")},
    {PWSprefs::DoubleClickRun, _("Execute Run command")},
   };

  short dca;
  if (isShift)
    m_item.GetShiftDCA(dca);
  else
    m_item.GetDCA(dca);

  bool useDefault = (dca < PWSprefs::minDCA || dca > PWSprefs::maxDCA);
  short defDCA =  short(PWSprefs::GetInstance()->
      GetPref(isShift ?
        PWSprefs::ShiftDoubleClickAction : PWSprefs::DoubleClickAction));
  if (useDefault) {
    iDCA = defDCA;
  } else {
    iDCA = dca;
  }
  // Following loop:
  // - sets CB's client data to pref value
  // - Adds " (default)" to default string
  // - Selects current value
  for (size_t i = 0; i < sizeof(dcaMapping)/sizeof(dcaMapping[0]); i++) {
    pcbox->SetClientData(i, reinterpret_cast<void *>(dcaMapping[i].pv));
    if (dcaMapping[i].pv == defDCA) {
      wxString dv = dcaMapping[i].name;
      dv += wxT(" ("); dv += _("default"); dv += wxT(")");
      pcbox->SetString(i, dv);
    }
    if (iDCA == dcaMapping[i].pv)
      pcbox->SetValue(dcaMapping[i].name);
  }
}


void AddEditPropSheet::ItemFieldsToPropSheet()
{
  std::vector<stringT> svec;
  std::vector<stringT>::iterator sviter;

  // Populate the group combo box
  m_core.GetUniqueGroups(svec);
  for (sviter = svec.begin(); sviter != svec.end(); sviter++)
    m_groupCtrl->Append(sviter->c_str());

  // select relevant group
  const StringX group = (m_type == ADD? tostringx(m_selectedGroup): m_item.GetGroup());
  if (!group.empty()) {
    bool foundGroup = false;
    for (size_t igrp = 0; igrp < svec.size(); igrp++) {
      if (group == svec[igrp].c_str()) {
        m_groupCtrl->SetSelection((int)igrp);
        foundGroup =true;
        break;
      }
    }
    if (!foundGroup)
      m_groupCtrl->SetValue(m_selectedGroup);
  }
  m_title = m_item.GetTitle().c_str();
  m_url = m_item.GetURL().c_str();
  PWSprefs *prefs = PWSprefs::GetInstance();

  // Enable Go button iff m_url isn't empty
  wxWindow *goBtn = FindWindow(ID_GO_BTN);
  if (goBtn != NULL) {
    goBtn->Enable(!m_url.empty());
  }

  // Load attachments for both Notes and standard Entries
  m_attachments.clear();
  m_item.GetAttachments(m_attachments);
  m_attachmentsModified = false;
  RefreshAttachmentsList();

  if (m_isNote) {
    // Secure Notes show their notes immediately when opened.
    m_isNotesHidden = false;
    m_notes = towxstring(m_item.GetNotes());
    long style = m_noteTX->GetExtraStyle();
    if (prefs->GetPref(PWSprefs::NotesWordWrap))
      style |= wxTE_WORDWRAP;
    else
      style &= ~wxTE_WORDWRAP;
    m_noteTX->SetExtraStyle(style);
    m_CTime = m_item.GetCTimeL().c_str();
    m_ATime = m_item.GetATimeL().c_str();
    m_RMTime = m_item.GetRMTimeL().c_str();
    return;
  }

  m_user = m_item.GetUser().c_str();
  m_email = m_item.GetEmail().c_str();
  m_password = m_item.GetPassword();
  if (prefs->GetPref(PWSprefs::ShowPWDefault)) {
    ShowPassword();
  } else {
    HidePassword();
  }

  m_PasswordCtrl->ChangeValue(m_password.c_str());
  if (m_PassphraseBtn != NULL) {
    m_PassphraseBtn->Enable(m_type != VIEW);
  }
  m_twoFactorKey = m_item.GetTwoFactorKey();
  if (m_TwoFactorKeyCtrl != NULL) {
    if (m_type != ADD && !m_twoFactorKey.empty()) {
      m_isTotpKeyHidden = true;
      m_TwoFactorKeyCtrl->ChangeValue(_("[Hidden]"));
      m_TwoFactorKeyCtrl->SetEditable(false);
      m_TwoFactorKeyCtrl->Enable(false);
      if (m_ViewTotpBtn != NULL) {
        m_ViewTotpBtn->SetLabel(_("View"));
        m_ViewTotpBtn->Enable(true);
      }
    } else {
      m_isTotpKeyHidden = false;
      m_TwoFactorKeyCtrl->ChangeValue(m_twoFactorKey.c_str());
      m_TwoFactorKeyCtrl->SetEditable(m_type != VIEW);
      m_TwoFactorKeyCtrl->Enable(true);
      if (m_ViewTotpBtn != NULL) {
        m_ViewTotpBtn->SetLabel(_("Hide"));
        m_ViewTotpBtn->Enable(!m_twoFactorKey.empty());
      }
    }
  }
  UpdateTotpDisplay();
  m_TotpTimer.Start(500);
  // Enable Send button iff m_email isn't empty
  wxWindow *sendBtn = FindWindow(ID_SEND_BTN);
#ifdef NOTYET
  sendBtn->Enable(!m_email.empty());
#endif
  // XXX since PWSRun not yet implemented in Linux, Send button's always disabled:
  if (sendBtn != NULL) {
    sendBtn->Enable(false);
  }
  m_notes = (m_type != ADD && m_isNotesHidden) ?
    wxString(_("[Notes hidden - click here to display]")) : towxstring(m_item.GetNotes());
  // Following has no effect under Linux :-(
  long style = m_noteTX->GetExtraStyle();
  if (prefs->GetPref(PWSprefs::NotesWordWrap))
    style |= wxTE_WORDWRAP;
  else
    style &= ~wxTE_WORDWRAP;
  m_noteTX->SetExtraStyle(style);
  m_autotype = m_item.GetAutoType().c_str();
  m_runcmd = m_item.GetRunCommand().c_str();

  // double-click actions:
  m_item.GetDCA(m_DCA, false);
  m_item.GetDCA(m_ShiftDCA, true);
  SetupDCAComboBoxes(m_DCAcomboBox, m_DCA, false);
  SetupDCAComboBoxes(m_SDCAcomboBox, m_ShiftDCA, true);

  // History: If we're adding, use preferences, otherwise,
  // get values from m_item
  if (m_type == ADD) {
    // Get history preferences
    PWSprefs *prefs1 = PWSprefs::GetInstance();
    m_keepPWHist = prefs1->GetPref(PWSprefs::SavePasswordHistory);
    m_maxPWHist = prefs1->GetPref(PWSprefs::NumPWHistoryDefault);
  } else { // EDIT or VIEW
    PWHistList pwhl;
    size_t pwh_max, num_err;

    const StringX pwh_str = m_item.GetPWHistory();
    if (!pwh_str.empty()) {
      m_PWHistory = towxstring(pwh_str);
      m_keepPWHist = CreatePWHistoryList(pwh_str,
                                         pwh_max, num_err,
                                         pwhl, PWSUtil::TMC_LOCALE);
      if (size_t(m_PWHgrid->GetNumberRows()) < pwhl.size()) {
        m_PWHgrid->AppendRows(pwhl.size() - m_PWHgrid->GetNumberRows());
      }
      m_maxPWHist = int(pwh_max);
      //reverse-sort the history entries so that we list the newest first
      std::sort(pwhl.begin(), pwhl.end(), newer());
      int row = 0;
      for (PWHistList::iterator iter = pwhl.begin(); iter != pwhl.end();
           ++iter) {
        m_PWHgrid->SetCellValue(row, 0, iter->changedate.c_str());
        m_PWHgrid->SetCellValue(row, 1, iter->password.c_str());
        row++;
      }
    } else { // empty history string
      // Get history preferences
      PWSprefs *prefs1 = PWSprefs::GetInstance();
      m_keepPWHist = prefs1->GetPref(PWSprefs::SavePasswordHistory);
      m_maxPWHist = prefs1->GetPref(PWSprefs::NumPWHistoryDefault);
    }
  } // m_type

  // Password Expiration
  m_XTime = m_CurXTime = m_item.GetXTimeL().c_str();
  if (m_XTime.empty())
    m_XTime = m_CurXTime = _("Never");
  m_item.GetXTime(m_tttXTime);

  m_item.GetXTimeInt(m_XTimeInt);

  wxCommandEvent dummy;
  wxDateTime earliestExp;
  if (m_tttXTime == 0) { // never expires
    m_OnRB->SetValue(false);
    m_InRB->SetValue(false);
    m_NeverRB->SetValue(true);
    earliestExp = wxDateTime::Now();
    dummy.SetEventObject(m_NeverRB);
  } else {
    earliestExp = wxDateTime(m_tttXTime);
    if (m_XTimeInt == 0) { // expiration specified as date
      m_OnRB->SetValue(true);
      m_InRB->SetValue(false);
      m_NeverRB->SetValue(false);
      m_ExpTimeCtrl->Enable(false);
      m_Recurring = false;
      dummy.SetEventObject(m_OnRB);
    } else { // exp. specified as interval
      m_OnRB->SetValue(false);
      m_InRB->SetValue(true);
      m_NeverRB->SetValue(false);
      m_ExpDate->Enable(false);
      m_ExpTimeCtrl->SetValue(m_XTimeInt);
      m_Recurring = true;
      dummy.SetEventObject(m_InRB);
    }
    m_RecurringCtrl->Enable(m_Recurring);
  }

  m_ExpDate->SetRange(earliestExp, wxDateTime(time_t(-1)));

  OnRadiobuttonSelected(dummy); // setup enable/disable of expiry-related controls
  // Modification times
  m_CTime = m_item.GetCTimeL().c_str();
  m_PMTime = m_item.GetPMTimeL().c_str();
  m_ATime = m_item.GetATimeL().c_str();
  m_RMTime = m_item.GetRMTimeL().c_str();

  // Password policy
  PWPolicy policy;
  // Populate the policy names combo box:
  m_cbxPolicyNames->Clear();
  m_cbxPolicyNames->Append(_("Default Policy"));
  m_core.GetPolicyNames(svec);
  for (sviter = svec.begin(); sviter != svec.end(); sviter++)
    m_cbxPolicyNames->Append(sviter->c_str());

  const bool specificPwPolicy = !m_item.GetPWPolicy().empty();
  m_defPWPRB->SetValue(!specificPwPolicy);
  m_ourPWPRB->SetValue(specificPwPolicy);
  if (specificPwPolicy) {
    m_cbxPolicyNames->SetSelection(0);
    m_item.GetPWPolicy(policy);
    policy.symbols = m_item.GetSymbols();
  } else { // no item-specific policy, either default or named
    // Select item's named policy, or Default
    const wxString itemPolName = m_item.GetPolicyName().c_str();
    if (!itemPolName.IsEmpty() &&
        m_core.GetPolicyFromName(tostringx(itemPolName), policy)) {
      m_cbxPolicyNames->SetValue(itemPolName);
    } else {
      m_cbxPolicyNames->SetSelection(0);
      policy = prefs->GetDefaultPolicy();
    }
  }
  UpdatePWPolicyControls(policy);
  EnablePWPolicyControls(specificPwPolicy);
  if (m_type == VIEW) {
    m_defPWPRB->Enable(false);
    m_ourPWPRB->Enable(false);
    m_cbxPolicyNames->Enable(false);
  }
}

/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_GO_BTN
 */

void AddEditPropSheet::OnGoButtonClick( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow() && !m_url.IsEmpty())
    ::wxLaunchDefaultBrowser(m_url, wxBROWSER_NEW_WINDOW);
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_BUTTON3
 */

void AddEditPropSheet::OnGenerateButtonClick( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow()) {
    PWPolicy pwp = GetSelectedPWPolicy();
    const uint16 charFlags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                             PWPolicy::UseDigits | PWPolicy::UseSymbols;
    if (m_ourPWPRB->GetValue() && (pwp.flags & charFlags) == 0) {
      wxMessageBox(_("Couldn't generate password - invalid policy"),
                   _("Error"), wxOK|wxICON_ERROR, this);
      return;
    }
    StringX password = pwp.MakeRandomPassword();
    if (password.empty()) {
      wxMessageBox(_("Couldn't generate password - invalid policy"),
                   _("Error"), wxOK|wxICON_INFORMATION, this);
      return;
    }

    PWSclipboard::GetInstance()->SetData(password);
    m_password = password.c_str();
    m_PasswordCtrl->ChangeValue(m_password.c_str());
    if (m_isPWHidden) {
      m_Password2Ctrl->ChangeValue(m_password.c_str());
    }
  }
}

void AddEditPropSheet::OnPassphraseButtonClick( wxCommandEvent& /* evt */ )
{
  PassphraseGenDlg dlg(this);
  if (dlg.ShowModal() == wxID_OK) {
    const StringX &passphrase = dlg.GetPassphrase();
    if (!passphrase.empty()) {
      PWSclipboard::GetInstance()->SetData(passphrase);
      m_password = passphrase;
      m_PasswordCtrl->ChangeValue(m_password.c_str());
      if (m_isPWHidden) {
        m_Password2Ctrl->ChangeValue(m_password.c_str());
      }
    }
  }
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_BUTTON2
 */

void AddEditPropSheet::OnShowHideClick( wxCommandEvent& /* evt */ )
{
  m_password = m_PasswordCtrl->GetValue().c_str(); // save visible password
  if (m_isPWHidden) {
    ShowPassword();
  } else {
    HidePassword();
  }
}

void AddEditPropSheet::ShowPassword()
{
  m_isPWHidden = false;
  m_ShowHideCtrl->SetLabel(_("&Hide"));

  // Per Dave Silvia's suggestion:
  // Following kludge since wxTE_PASSWORD style is immutable
  wxTextCtrl *tmp = m_PasswordCtrl;
  const wxString pwd = m_password.c_str();
  m_PasswordCtrl = new wxTextCtrl(m_BasicPanel, ID_TEXTCTRL2,
                                  pwd,
                                  wxDefaultPosition, wxDefaultSize,
                                  0);
  if (!pwd.IsEmpty()) {
    m_PasswordCtrl->ChangeValue(pwd);
    m_PasswordCtrl->SetModified(true);
  }
  m_PasswordCtrl->MoveAfterInTabOrder(m_UsernameCtrl);
  m_BasicFGSizer->Replace(tmp, m_PasswordCtrl);
  delete tmp;
  m_BasicFGSizer->Layout();
  // Disable confirmation Ctrl, as the user can see the password entered
  m_Password2Ctrl->Clear();
  m_Password2Ctrl->Enable(false);
}

void AddEditPropSheet::HidePassword()
{
  m_isPWHidden = true;
  m_ShowHideCtrl->SetLabel(_("&Show"));

  // Per Dave Silvia's suggestion:
  // Following kludge since wxTE_PASSWORD style is immutable
  // Need verification as the user can not see the password entered
  wxTextCtrl *tmp = m_PasswordCtrl;
  const wxString pwd = m_password.c_str();
  m_PasswordCtrl = new wxTextCtrl(m_BasicPanel, ID_TEXTCTRL2,
                                  pwd,
                                  wxDefaultPosition, wxDefaultSize,
                                  wxTE_PASSWORD);
  ApplyPasswordFont(m_PasswordCtrl);
  m_PasswordCtrl->MoveAfterInTabOrder(m_UsernameCtrl);
  m_BasicFGSizer->Replace(tmp, m_PasswordCtrl);
  delete tmp;
  m_BasicFGSizer->Layout();
  if (!pwd.IsEmpty()) {
    m_PasswordCtrl->ChangeValue(pwd);
    m_PasswordCtrl->SetModified(true);
  }
  m_Password2Ctrl->ChangeValue(pwd);
  m_Password2Ctrl->Enable(true);
}

static void GetSelectedDCA(const wxComboBox *pcbox, short &val,
                           short lastval, short defval)
{
  int sel = pcbox->GetSelection();
  intptr_t ival = -1;
  if (sel == wxNOT_FOUND) { // no selection
    val = (lastval == defval) ? -1 : lastval;
  } else {
    ival = reinterpret_cast<intptr_t>(pcbox->GetClientData(sel));
    val = (ival == defval) ? -1 : ival;
  }
}

void AddEditPropSheet::OnOk(wxCommandEvent& /* evt */)
{
  if (Validate() && TransferDataFromWindow()) {
    time_t t;
    const wxString group = m_groupCtrl->GetValue();

    if (m_isNote) {
      if (m_title.IsEmpty()) {
        GetBookCtrl()->SetSelection(0);
        wxWindow *titleWin = FindWindow(ID_TEXTCTRL5);
        if (titleWin != NULL) {
          titleWin->SetFocus();
        }
        wxMessageBox(_("This note must have a title"),
                     _("Error"), wxOK|wxICON_INFORMATION, this);
        return;
      }

      if (m_type != VIEW && m_ourPWPRB->GetValue()) {
      const PWPolicy customPwp = GetPWPolicyFromUI();
      const uint16 charFlags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                               PWPolicy::UseDigits | PWPolicy::UseSymbols;
      if ((customPwp.flags & charFlags) == 0) {
        wxMessageBox(_("At least one type of character (lowercase, uppercase, digits, or symbols) must be chosen"),
                     _("Policy Error"), wxOK | wxICON_ERROR, this);
        return;
      }
    }

    switch (m_type) {
      case EDIT: {
        if (m_isNotesHidden)
          m_notes = m_item.GetNotes().c_str();
        const bool bIsModified = (group   != m_item.GetGroup().c_str() ||
                                  m_title != m_item.GetTitle().c_str() ||
                                  m_notes != m_item.GetNotes().c_str() ||
                                  m_url   != m_item.GetURL().c_str()   ||
                                  m_attachmentsModified                ||
                                  !m_item.IsNote());
        if (bIsModified) {
          m_item.SetGroup(tostringx(group));
          m_item.SetTitle(tostringx(m_title));
          m_item.SetNotes(tostringx(m_notes));
          m_item.SetURL(tostringx(m_url));
          m_item.SetNote(true);
          if (m_attachmentsModified) {
            m_item.SetAttachments(m_attachments);
          }
          time(&t);
          m_item.SetRMTime(t);
        }
        uuid_array_t uuid;
        m_item.GetUUID(uuid);
        ItemListIter listpos = m_core.Find(uuid);
        ASSERT(listpos != m_core.GetEntryEndIter());
        if (listpos != m_core.GetEntryEndIter()) {
          m_core.Execute(EditEntryCommand::Create(&m_core,
                                                  m_core.GetEntry(listpos),
                                                  m_item));
          if (m_ui)
            m_ui->GUIRefreshEntry(m_item);
        }
        break;
      }
      case ADD:
        m_item.SetGroup(tostringx(group));
        m_item.SetTitle(tostringx(m_title));
        m_item.SetNotes(tostringx(m_notes));
        m_item.SetURL(tostringx(m_url));
        m_item.SetNote(true);
        if (!m_attachments.empty()) {
          m_item.SetAttachments(m_attachments);
        }
        time(&t);
        m_item.SetCTime(t);
        break;
      case VIEW:
        break;
      default:
        ASSERT(0);
        break;
      }
      EndModal(wxID_OK);
      return;
    }

    const StringX password = tostringx(m_PasswordCtrl->GetValue());
    StringX twoFactorKey = GetEffectiveTotpKey();

    if (!twoFactorKey.empty()) {
      PWSTotp::TOTP_Result totpRes = PWSTotp::Success;
      if (PWSTotp::IsOtpAuthUri(twoFactorKey)) {
        StringX extracted;
        totpRes = PWSTotp::ExtractSecretFromOtpAuthUri(twoFactorKey, extracted);
        if (totpRes == PWSTotp::Success) {
          twoFactorKey = extracted;
        }
      } else {
        totpRes = PWSTotp::ValidateTotpKey(twoFactorKey);
      }
      if (totpRes != PWSTotp::Success) {
        GetBookCtrl()->SetSelection(0);
        if (m_isTotpKeyHidden && m_TwoFactorKeyCtrl != NULL) {
          m_isTotpKeyHidden = false;
          m_TwoFactorKeyCtrl->ChangeValue(m_twoFactorKey.c_str());
          m_TwoFactorKeyCtrl->Enable(true);
          m_TwoFactorKeyCtrl->SetEditable(m_type != VIEW);
          if (m_ViewTotpBtn != NULL) {
            m_ViewTotpBtn->SetLabel(_("Hide"));
            m_ViewTotpBtn->Enable(!m_twoFactorKey.empty());
          }
        }
        if (m_TwoFactorKeyCtrl != NULL) {
          m_TwoFactorKeyCtrl->SetFocus();
        }
        wxMessageBox(wxString(PWSTotp::GetTotpErrorString(totpRes)),
                     _("Invalid TOTP Key"), wxOK | wxICON_ERROR, this);
        return;
      }
    }

    if (m_title.IsEmpty() || password.empty()) {
      GetBookCtrl()->SetSelection(0);
      if (m_title.IsEmpty())
        FindWindow(ID_TEXTCTRL5)->SetFocus();
      else
        m_PasswordCtrl->SetFocus();

      wxMessageBox(wxString::Format(wxString(_("This entry must have a %ls")),
                                    (m_title.IsEmpty() ? _("title"): _("password"))),
                   _("Error"), wxOK|wxICON_INFORMATION, this);
      return;
    }

    if (m_isPWHidden) { // hidden passwords - compare both values
      const StringX p2 = tostringx(m_Password2Ctrl->GetValue());
      if (password != p2) {
        wxMessageDialog msg(this, _("Passwords do not match"), _("Error"),
                            wxOK|wxICON_ERROR);
        msg.ShowModal();
        return;
      }
    }

    if (m_type == EDIT && !m_item.IsTwoFactorKeyEmpty() &&
        twoFactorKey != m_item.GetTwoFactorKey()) {
      const wxString warnMsg = twoFactorKey.empty()
          ? _("You are about to remove the existing TOTP secret key.\n\n"
              "Removing or changing a TOTP secret key can cause permanent loss "
              "of access to this account if you do not have a backup or recovery codes.\n\n"
              "Are you sure you want to save this change?")
          : _("You are about to change the existing TOTP secret key.\n\n"
              "Changing a TOTP secret key can cause permanent loss of access "
              "to this account if the new key is incorrect or you do not have a backup.\n\n"
              "Are you sure you want to save this change?");
      if (wxMessageBox(warnMsg, _("Confirm TOTP Key Change"),
                       wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES) {
        GetBookCtrl()->SetSelection(0);
        if (!m_isTotpKeyHidden && m_TwoFactorKeyCtrl != NULL) {
          m_TwoFactorKeyCtrl->SetFocus();
        }
        return;
      }
    }

    if (m_type != VIEW && m_ourPWPRB->GetValue()) {
      const PWPolicy customPwp = GetPWPolicyFromUI();
      const uint16 charFlags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                               PWPolicy::UseDigits | PWPolicy::UseSymbols;
      if ((customPwp.flags & charFlags) == 0) {
        wxMessageBox(_("At least one type of character (lowercase, uppercase, digits, or symbols) must be chosen"),
                     _("Policy Error"), wxOK | wxICON_ERROR, this);
        return;
      }
    }

    switch (m_type) {
    case EDIT: {
      bool bIsModified, bIsPSWDModified;
      short lastDCA, lastShiftDCA;
      const PWSprefs *prefs = PWSprefs::GetInstance();
      m_item.GetDCA(lastDCA);
      GetSelectedDCA(m_DCAcomboBox, m_DCA, lastDCA,
                     short(prefs->GetPref(PWSprefs::DoubleClickAction)));

      m_item.GetShiftDCA(lastShiftDCA);
      GetSelectedDCA(m_SDCAcomboBox, m_ShiftDCA, lastShiftDCA,
                     short(prefs->GetPref(PWSprefs::ShiftDoubleClickAction)));
      // Check if modified
      int lastXTimeInt;
      m_item.GetXTimeInt(lastXTimeInt);
      time_t lastXtime;
      m_item.GetXTime(lastXtime);
      // Following ensures that untouched & hidden note
      // isn't marked as modified. Relies on fact that
      // Note field can't be modified w/o first getting focus
      // and that we turn off m_isNotesHidden when that happens.
      if (m_type != ADD && m_isNotesHidden)
        m_notes = m_item.GetNotes().c_str();

      // Create a new PWHistory string based on settings in this dialog, and compare it
      // with the PWHistory string from the item being edited, to see if the user modified it.
      // Note that we are not erasing the history here, even if the user has chosen to not
      // track PWHistory.  So there could be some password entries in the history
      // but the first byte could be zero, meaning we are not tracking it _FROM_NOW_.
      // Clearing the history is something the user must do himself with the "Clear History" button

      // First, Get a list of all password history entries
      size_t pwh_max, num_err;
      PWHistList pwhl;
      (void)CreatePWHistoryList(tostringx(m_PWHistory), pwh_max, num_err,
                                pwhl, PWSUtil::TMC_LOCALE);

      // Create a new PWHistory header, as per settings in this dialog
      size_t numEntries = std::min(pwhl.size(), static_cast<size_t>(m_maxPWHist));
      m_PWHistory = towxstring(MakePWHistoryHeader(m_keepPWHist, m_maxPWHist, numEntries));
      //reverse-sort the history entries to retain only the newest
      std::sort(pwhl.begin(), pwhl.end(), newer());
      // Now add all the existing history entries, up to a max of what the user wants to track
      // This code is from CItemData::UpdatePasswordHistory()
      PWHistList::iterator iter;
      for (iter = pwhl.begin(); iter != pwhl.end() && numEntries > 0; iter++, numEntries--) {
        StringX buffer;
        Format(buffer, _T("%08x%04x%ls"),
               static_cast<long>(iter->changetttdate), iter->password.length(),
               iter->password.c_str());
        m_PWHistory += towxstring(buffer);
      }

      wxASSERT_MSG(numEntries ==0, wxT("Could not save existing password history entries"));

      const bool oldSpecific = !m_item.GetPWPolicy().empty();
      const StringX oldPolName = m_item.GetPolicyName();
      const bool newSpecific = m_ourPWPRB->GetValue();
      wxString newPolNameWx;
      if (!newSpecific) {
        newPolNameWx = m_cbxPolicyNames->GetValue();
        if (newPolNameWx == _("Default Policy"))
          newPolNameWx = wxEmptyString;
      }
      const StringX newPolName = tostringx(newPolNameWx);

      PWPolicy pwp;
      bool policyChanged = (oldSpecific != newSpecific) || (oldPolName != newPolName);
      if (newSpecific) {
        pwp = GetPWPolicyFromUI();
        if (oldSpecific) {
          PWPolicy oldPWP;
          m_item.GetPWPolicy(oldPWP);
          oldPWP.symbols = m_item.GetSymbols();
          if (oldPWP.symbols.empty() && (oldPWP.flags & PWPolicy::UseSymbols)) {
            oldPWP.symbols = (oldPWP.flags & PWPolicy::MakePronounceable)
                                 ? CPasswordCharPool::GetPronounceableSymbols().c_str()
                                 : CPasswordCharPool::GetDefaultSymbols().c_str();
          }
          if (oldPWP != pwp)
            policyChanged = true;
        }
      }

      bIsModified = (m_convertingNoteToEntry                         ||
                     m_attachmentsModified                           ||
                     group        != m_item.GetGroup().c_str()       ||
                     m_title      != m_item.GetTitle().c_str()       ||
                     m_user       != m_item.GetUser().c_str()        ||
                     m_notes      != m_item.GetNotes().c_str()       ||
                     m_url        != m_item.GetURL().c_str()         ||
                     m_email      != m_item.GetEmail().c_str()       ||
                     m_autotype   != m_item.GetAutoType().c_str()    ||
                     m_runcmd     != m_item.GetRunCommand().c_str()  ||
                     m_DCA        != lastDCA                         ||
                     m_ShiftDCA   != lastShiftDCA                    ||
                     m_PWHistory  != m_item.GetPWHistory().c_str()   ||
                     m_tttXTime   != lastXtime                       ||
                     m_XTimeInt   != lastXTimeInt                    ||
                     twoFactorKey != m_item.GetTwoFactorKey()        ||
                     policyChanged);

      bIsPSWDModified = (password != m_item.GetPassword());

      if (bIsModified) {
        // Just modify all - even though only 1 may have actually been modified
        m_item.SetGroup(tostringx(group));
        m_item.SetTitle(tostringx(m_title));
        m_item.SetUser(m_user.empty() ?
                       PWSprefs::GetInstance()->
                       GetPref(PWSprefs::DefaultUsername).c_str() : m_user.c_str());
        m_item.SetNotes(tostringx(m_notes));
        m_item.SetURL(tostringx(m_url));
        m_item.SetEmail(tostringx(m_email));
        m_item.SetTwoFactorKey(twoFactorKey);
        m_item.SetAutoType(tostringx(m_autotype));
        m_item.SetRunCommand(tostringx(m_runcmd));
        m_item.SetPWHistory(tostringx(m_PWHistory));
        if (newSpecific) {
          m_item.SetPWPolicy(pwp);
          m_item.SetSymbols(pwp.symbols);
          m_item.SetPolicyName(wxEmptyString);
        } else {
          m_item.SetPWPolicy(wxEmptyString);
          m_item.SetSymbols(wxEmptyString);
          m_item.SetPolicyName(newPolName);
        }
        m_item.SetDCA(m_DCA);
        m_item.SetShiftDCA(m_ShiftDCA);
        if (m_attachmentsModified) {
          m_item.SetAttachments(m_attachments);
        }
        if (m_convertingNoteToEntry) {
          m_item.SetNote(false);
        }
      } // bIsModified

      time(&t);
      if (bIsPSWDModified) {
        m_item.UpdatePassword(password);
        m_item.SetPMTime(t);
      }
      if (bIsModified || bIsPSWDModified)
        m_item.SetRMTime(t);
      if (m_tttXTime != lastXtime)
        m_item.SetXTime(m_tttXTime);
      if (m_XTimeInt != lastXTimeInt)
        m_item.SetXTimeInt(m_XTimeInt);
      // All fields in m_item now reflect user's edits
      // Let's update the core's data
      uuid_array_t uuid;
      m_item.GetUUID(uuid);
      ItemListIter listpos = m_core.Find(uuid);
      ASSERT(listpos != m_core.GetEntryEndIter());
      m_core.Execute(EditEntryCommand::Create(&m_core,
                                              m_core.GetEntry(listpos),
                                              m_item));
      if (m_ui)
        m_ui->GUIRefreshEntry(m_item);
    }
      break;

    case ADD:
      m_item.SetGroup(tostringx(group));
      m_item.SetTitle(tostringx(m_title));
      m_item.SetUser(m_user.empty() ?
                     PWSprefs::GetInstance()->
                      GetPref(PWSprefs::DefaultUsername).c_str() : m_user.c_str());
      m_item.SetNotes(tostringx(m_notes));
      m_item.SetURL(tostringx(m_url));
      m_item.SetEmail(tostringx(m_email));
      m_item.SetTwoFactorKey(twoFactorKey);
      m_item.SetPassword(password);
      m_item.SetAutoType(tostringx(m_autotype));
      m_item.SetRunCommand(tostringx(m_runcmd));
      m_item.SetDCA(m_DCA);
      m_item.SetShiftDCA(m_ShiftDCA);
      if (!m_attachments.empty()) {
        m_item.SetAttachments(m_attachments);
      }
      time(&t);
      m_item.SetCTime(t);
      if (m_keepPWHist)
        m_item.SetPWHistory(MakePWHistoryHeader(TRUE, m_maxPWHist, 0));

      m_item.SetXTime(m_tttXTime);
      if (m_XTimeInt > 0 && m_XTimeInt <= 3650)
        m_item.SetXTimeInt(m_XTimeInt);
      if (m_ourPWPRB->GetValue()) {
        const PWPolicy pwp = GetPWPolicyFromUI();
        m_item.SetPWPolicy(pwp);
        m_item.SetSymbols(pwp.symbols);
        m_item.SetPolicyName(wxEmptyString);
      } else {
        wxString polName = m_cbxPolicyNames->GetValue();
        if (polName == _("Default Policy"))
          polName = wxEmptyString;
        m_item.SetPWPolicy(wxEmptyString);
        m_item.SetSymbols(wxEmptyString);
        m_item.SetPolicyName(tostringx(polName));
      }

#ifdef NOTYET
      if (m_AEMD.ibasedata > 0) {
        // Password in alias format AND base entry exists
        // No need to check if base is an alias as already done in
        // call to PWScore::ParseBaseEntryPWD
        uuid_array_t alias_uuid;
        m_item.GetUUID(alias_uuid);
        m_AEMD.pcore->AddDependentEntry(m_AEMD.base_uuid, alias_uuid, CItemData::ET_ALIAS);
        m_item.SetPassword(_T("[Alias]"));
        m_item.SetAlias();
        ItemListIter iter = m_AEMD.pcore->Find(m_AEMD.base_uuid);
        if (iter != m_AEMD.pDbx->End()) {
          const CItemData &cibase = iter->second;
          DisplayInfo *di = (DisplayInfo *)cibase.GetDisplayInfo();
          int nImage = m_AEMD.pDbx->GetEntryImage(cibase);
          m_AEMD.pDbx->SetEntryImage(di->list_index, nImage, true);
          m_AEMD.pDbx->SetEntryImage(di->tree_item, nImage, true);
        }
      } else {
        m_item.SetPassword(m_AEMD.realpassword);
        m_item.SetNormal();
      }
#endif
      if (m_item.IsAlias()) {
        m_item.SetXTime((time_t)0);
        m_item.SetPWPolicy(wxEmptyString);
        m_item.SetSymbols(wxEmptyString);
        m_item.SetPolicyName(wxEmptyString);
      } else {
        m_item.SetXTime(m_tttXTime);
      }
      break;
    case VIEW:
      // No Update
      break;
    default:
      ASSERT(0);
      break;
    }
    EndModal(wxID_OK);
  }
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX1
 */

void AddEditPropSheet::OnKeepHistoryClick(wxCommandEvent &)
{
   if (Validate() && TransferDataFromWindow()) {
     // disable spinbox if checkbox is false
     m_MaxPWHistCtrl->Enable(m_keepPWHist);
   }
}


#if 0 // XXX Remove, as we did away with this checkbox!
void AddEditPropSheet::OnOverrideDCAClick( wxCommandEvent& /* evt */ )
{
  if (Validate() && TransferDataFromWindow()) {
    m_DCAcomboBox->Enable(!m_useDefaultDCA);
    if (m_useDefaultDCA) { // restore default
      short dca = short(PWSprefs::GetInstance()->
                        GetPref(PWSprefs::DoubleClickAction));
      for (size_t i = 0; i < sizeof(dcaMapping)/sizeof(dcaMapping[0]); i++)
        if (dca == dcaMapping[i].pv) {
          m_DCAcomboBox->SetValue(dcaMapping[i].name);
          break;
        }
      m_DCA = -1; // 'use default' value
    }
  }
}
#endif

void AddEditPropSheet::SetXTime(wxObject *src)
{
  if (Validate() && TransferDataFromWindow()) {
    wxDateTime xdt;
    if (src == m_ExpDate) { // expiration date changed, update interval
      xdt = m_ExpDate->GetValue();
      xdt.SetHour(0);
      xdt.SetMinute(1);
      wxTimeSpan delta = xdt.Subtract(wxDateTime::Today());
      m_XTimeInt = delta.GetDays();
      m_XTime = xdt.FormatDate();
    } else if (src == m_ExpTimeCtrl) { // expiration interval changed, update date
      // If it's a non-recurring interval, just set XTime to
      // now + interval, XTimeInt should be stored as zero
      // (one-shot semantics)
      // Otherwise, XTime += interval, keep XTimeInt
        xdt = wxDateTime::Now();
        xdt += wxDateSpan(0, 0, 0, m_XTimeInt);
        m_ExpDate->SetValue(xdt);
        m_XTime = xdt.FormatDate();
      if (m_Recurring) {
        wxString rstr;
        rstr.Printf(_(" (every %d days)"), m_XTimeInt);
        m_XTime += rstr;
      } // recurring
    } else {
      ASSERT(0);
    }
    m_tttXTime = xdt.GetTicks();
    Validate(); TransferDataToWindow();
  } // Validated & transferred from controls
}

/*!
 * wxEVT_COMMAND_RADIOBUTTON_SELECTED event handler for ID_RADIOBUTTON
 */

void AddEditPropSheet::OnRadiobuttonSelected( wxCommandEvent& evt )
{
  bool On = (evt.GetEventObject() == m_OnRB);
  bool Never = (evt.GetEventObject() == m_NeverRB);

  if (Never) {
    m_XTime = _("Never");
    m_CurXTime.Clear();
    m_tttXTime = time_t(0);
    m_XTimeInt = 90;
    wxDateTime xdt(wxDateTime::Now());
    xdt += wxDateSpan(0, 0, 0, m_XTimeInt);
    m_ExpDate->SetValue(xdt);
    m_Recurring = false;
    TransferDataToWindow();
  }

  m_ExpDate->Enable(On && !Never);
  m_ExpTimeCtrl->Enable(!On && !Never);
  m_RecurringCtrl->Enable(!On && !Never);
}


/*!
 * wxEVT_COMMAND_RADIOBUTTON_SELECTED event handler for ID_RADIOBUTTON2
 */

void AddEditPropSheet::OnPWPRBSelected( wxCommandEvent& evt )
{
  const bool useCustom = (evt.GetEventObject() != m_defPWPRB);
  if (!useCustom) {
    PWPolicy policy;
    const wxString polName = m_cbxPolicyNames->GetValue();
    if (polName.IsEmpty() || polName == _("Default Policy") ||
        !m_core.GetPolicyFromName(tostringx(polName), policy)) {
      policy = PWSprefs::GetInstance()->GetDefaultPolicy();
    }
    UpdatePWPolicyControls(policy);
  }
  EnablePWPolicyControls(useCustom);
}

void AddEditPropSheet::ShowPWPSpinners(bool show)
{
  m_pwMinsGSzr->Layout();
}

/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX7
 */

void AddEditPropSheet::OnEZreadOrPronounceable(wxCommandEvent& evt)
{
 if (Validate() && TransferDataFromWindow()) {
     ShowPWPSpinners(!evt.IsChecked());
 }
}

void AddEditPropSheet::EnableNonHexCBs(bool enable)
{
  EnableSizerChildren(m_pwMinsGSzr, enable);
}

/*!
 * wxEVT_SET_FOCUS event handler for ID_TEXTCTRL7
 */

void AddEditPropSheet::OnNoteSetFocus( wxFocusEvent& /* evt */ )
{
  if (m_type != ADD && m_isNotesHidden) {
    m_isNotesHidden = false;
    m_notes = m_item.GetNotes().c_str();
    m_noteTX->ChangeValue(m_notes);
  }
}

PWPolicy AddEditPropSheet::GetPWPolicyFromUI()
{
  wxASSERT_MSG(m_ourPWPRB->GetValue() && !m_defPWPRB->GetValue(), wxT("Trying to get Password policy from UI when db defaults are to be used"));

  PWPolicy pwp;

  pwp.length = m_pwpLenCtrl->GetValue();
  pwp.flags = 0;
  if (m_pwpUseLowerCtrl->GetValue()) {
    pwp.flags |= PWPolicy::UseLowercase;
  }
  if (m_pwpUseUpperCtrl->GetValue()) {
    pwp.flags |= PWPolicy::UseUppercase;
  }
  if (m_pwpUseDigitsCtrl->GetValue()) {
    pwp.flags |= PWPolicy::UseDigits;
  }
  if (m_pwpSymCtrl->GetValue()) {
    pwp.flags |= PWPolicy::UseSymbols;
    if (m_ownsymbols != NULL)
      m_symbols = m_ownsymbols->GetValue();
    pwp.symbols = tostringx(m_symbols);
  }

  if (m_pwpPronounceCtrl->GetValue())
    pwp.flags |= PWPolicy::MakePronounceable;

  return pwp;
}

PWPolicy AddEditPropSheet::GetSelectedPWPolicy()
{
  PWPolicy pwp;
  if (m_defPWPRB->GetValue()) {
    const wxString polName = m_cbxPolicyNames->GetValue();
    if (polName.IsEmpty() || polName == _("Default Policy") ||
        !m_core.GetPolicyFromName(tostringx(polName), pwp)) {
      pwp = PWSprefs::GetInstance()->GetDefaultPolicy();
    }
  } else {
    pwp = GetPWPolicyFromUI();
  }
  return pwp;
}

void AddEditPropSheet::OnUpdateResetPWPolicyButton(wxUpdateUIEvent& evt)
{
  evt.Enable(m_ourPWPRB->GetValue());
}

/*
 * Just trying to give the user some visual indication that
 * the password length has to be bigger than the sum of all
 * "at least" lengths.  This is not comprehensive & foolproof
 * since there are far too many ways to make the password length
 * smaller than the sum of "at least" lengths, to even think of.
 *
 * In OnOk(), we just ensure the password length is greater than
 * the sum of all enabled "at least" lengths.  We have to do this in the
 * UI, or else password generation crashes
 */
void AddEditPropSheet::OnAtLeastChars(wxSpinEvent& /*evt*/)
{
  const int min = GetRequiredPWLength();
  //m_pwpLenCtrl->SetRange(min, pwlenCtrl->GetMax());
  if (min > m_pwpLenCtrl->GetValue())
    m_pwpLenCtrl->SetValue(min);
}

int AddEditPropSheet::GetRequiredPWLength() const {
  return 0;
}

void AddEditPropSheet::OnClearPWHist(wxCommandEvent& /*evt*/)
{
  m_PWHgrid->ClearGrid();
  if (m_MaxPWHistCtrl->TransferDataFromWindow() && m_keepPWHist && m_maxPWHist > 0) {
    m_PWHistory = towxstring(MakePWHistoryHeader(m_keepPWHist, m_maxPWHist, 0));
  }
  else
    m_PWHistory.Empty();
}



/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX8
 */

void AddEditPropSheet::OnPronouceableCBClick( wxCommandEvent& evt)
{
  stringT st_symbols;
  if (evt.IsChecked()) {
    st_symbols = CPasswordCharPool::GetPronounceableSymbols();
  } else { // not checked - restore default symbols to appropriate value
    st_symbols = CPasswordCharPool::GetDefaultSymbols();
  }
  m_symbols = st_symbols.c_str();
  m_ownsymbols->SetValue(m_symbols);
}

/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_BUTTON9
 */

void AddEditPropSheet::OnSendButtonClick( wxCommandEvent& event )
{
  UNREFERENCED_PARAMETER(event);
  /*
   * Format is the standard 'mailto:' rules as per RFC 2368.
   * 'mailto:' is prefixed the the string passed to this routine.
   *
   * sAddress[sHeaders]
   *
   * sAddress
   *  One or more valid email addresses separated by a semicolon.
   *  You must use Internet-safe characters. Use %20 for the space character.
   *
   * sHeaders
   *  Optional. One or more name-value pairs. The first pair should be
   *  prefixed by a "?" and any additional pairs should be prefixed by a "&".
   *
   *  The name can be one of the following strings:
   *    subject
   *       Text to appear in the subject line of the message.
   *    body
   *       Text to appear in the body of the message.
   *    CC
   *       Addresses to be included in the "cc" (carbon copy) section of the
   *       message.
   *    BCC
   *       Addresses to be included in the "bcc" (blind carbon copy) section
   *       of the message.
   *
   * Example:
   *   user@example.com?subject=Message Title&body=Message Content"
   */
  if (Validate() && TransferDataFromWindow() && !m_email.IsEmpty()) {
    StringX mail_cmd= tostringx(_("mailto:"));
    mail_cmd += tostringx(m_email);
    PWSRun runner;
    runner.issuecmd(mail_cmd, wxEmptyString, false);
  }
}


/*!
 * wxEVT_COMMAND_COMBOBOX_SELECTED event handler for ID_POLICYLIST
 */

void AddEditPropSheet::OnPolicylistSelected( wxCommandEvent& event )
{
  const wxString polName = event.GetString();
  PWPolicy policy;
  if (polName == _("Default Policy")) {
    policy = PWSprefs::GetInstance()->GetDefaultPolicy();
  } else {
    if (!m_core.GetPolicyFromName(tostringx(polName), policy)) {
      pws_os::Trace(wxT("Couldn't find policy %ls\n"), ToStr(polName));
      return;
    }
  }
  m_defPWPRB->SetValue(true);
  UpdatePWPolicyControls(policy);
  EnablePWPolicyControls(false);
}


/*!
 * wxEVT_DATE_CHANGED event handler for ID_DATECTRL
 */

void AddEditPropSheet::OnExpDateChanged( wxDateEvent& event )
{
  SetXTime(event.GetEventObject());
}


/*!
 * wxEVT_COMMAND_SPINCTRL_UPDATED event handler for ID_SPINCTRL2
 */

void AddEditPropSheet::OnExpIntervalChanged( wxSpinEvent& event )
{
  SetXTime(event.GetEventObject());
}


/*!
 * wxEVT_COMMAND_CHECKBOX_CLICKED event handler for ID_CHECKBOX6
 */

void AddEditPropSheet::OnSymbolsCB( wxCommandEvent& event )
{
  bool checked = event.IsChecked();
  m_ownsymbols->Enable(checked);
  FindWindow(ID_RESET_SYMBOLS)->Enable(checked);
}


/*!
 * wxEVT_SET_FOCUS event handler for IDC_OWNSYMBOLS
 */

void AddEditPropSheet::OnOwnSymSetFocus( wxFocusEvent& event )
{
////@begin wxEVT_SET_FOCUS event handler for IDC_OWNSYMBOLS in AddEditPropSheet.
  // Before editing this code, remove the block markers.
  event.Skip();
////@end wxEVT_SET_FOCUS event handler for IDC_OWNSYMBOLS in AddEditPropSheet.
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_RESET_SYMBOLS
 */

void AddEditPropSheet::OnResetSymbolsClick( wxCommandEvent& WXUNUSED(event) )
{
  stringT st_symbols;
  if (m_pwpPronounceCtrl->GetValue())
    st_symbols = CPasswordCharPool::GetPronounceableSymbols();
  else
    st_symbols = CPasswordCharPool::GetDefaultSymbols();
  m_symbols = st_symbols.c_str();
  m_ownsymbols->SetValue(m_symbols);
}

StringX AddEditPropSheet::GetEffectiveTotpKey() const
{
  if (m_isTotpKeyHidden) {
    return m_twoFactorKey;
  }
  if (m_TwoFactorKeyCtrl != NULL) {
    return tostringx(m_TwoFactorKeyCtrl->GetValue());
  }
  return StringX();
}

void AddEditPropSheet::UpdateTotpDisplay()
{
  if (m_TwoFactorKeyCtrl == NULL || m_TotpCodeLabel == NULL || m_CopyTotpBtn == NULL) {
    return;
  }
  const StringX key = GetEffectiveTotpKey();
  if (key.empty()) {
    m_TotpCodeLabel->SetLabel(wxEmptyString);
    m_CopyTotpBtn->Enable(false);
    if (m_TotpQrBtn != NULL) {
      m_TotpQrBtn->Enable(false);
    }
    return;
  }

  if (PWSTotp::IsOtpAuthUri(key)) {
    StringX tmpSecret;
    const PWSTotp::TOTP_Result uriRc = PWSTotp::ExtractSecretFromOtpAuthUri(key, tmpSecret);
    m_TotpCodeLabel->SetLabel(wxString(PWSTotp::GetTotpErrorString(uriRc)));
    m_CopyTotpBtn->Enable(false);
    if (m_TotpQrBtn != NULL) {
      m_TotpQrBtn->Enable(false);
    }
    return;
  }

  time_t timeNow = 0;
  double ratioExpired = 0.0;
  PWSTotp::GetCurrentTotpIntervalInformation(
      PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS, 0, timeNow, ratioExpired);
  uint32_t codeNum = PWSTotp::TOTP_INVALID_AUTH_CODE;
  const PWSTotp::TOTP_Result rc = PWSTotp::GenerateTotpCodeAtTime(key, timeNow, codeNum);
  if (rc == PWSTotp::Success) {
    const StringX codeStr = PWSTotp::TotpCodeToString(codeNum);
    int secsLeft = static_cast<int>(PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS) -
                   static_cast<int>(ratioExpired * PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS);
    if (secsLeft < 1) secsLeft = 1;
    if (secsLeft > PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS)
      secsLeft = PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS;
    wxString display;
    if (codeStr.size() == 6) {
      display = wxString::Format(wxT("%ls %ls (%ds)"),
                                 codeStr.substr(0, 3).c_str(),
                                 codeStr.substr(3, 3).c_str(),
                                 secsLeft);
    } else {
      display = wxString::Format(wxT("%ls (%ds)"), codeStr.c_str(), secsLeft);
    }
    m_TotpCodeLabel->SetLabel(display);
    m_CopyTotpBtn->Enable(true);
    if (m_TotpQrBtn != NULL) {
      m_TotpQrBtn->Enable(true);
    }
  } else {
    m_TotpCodeLabel->SetLabel(wxString(PWSTotp::GetTotpErrorString(rc)));
    m_CopyTotpBtn->Enable(false);
    if (m_TotpQrBtn != NULL) {
      m_TotpQrBtn->Enable(false);
    }
  }
}

void AddEditPropSheet::OnViewHideTotpClick(wxCommandEvent& WXUNUSED(event))
{
  if (m_TwoFactorKeyCtrl == NULL || m_ViewTotpBtn == NULL) {
    return;
  }
  if (m_isTotpKeyHidden) {
    m_isTotpKeyHidden = false;
    m_TwoFactorKeyCtrl->ChangeValue(m_twoFactorKey.c_str());
    m_TwoFactorKeyCtrl->Enable(true);
    m_TwoFactorKeyCtrl->SetEditable(m_type != VIEW);
    m_ViewTotpBtn->SetLabel(_("Hide"));
    m_ViewTotpBtn->Enable(!m_twoFactorKey.empty());
    if (m_type != VIEW) {
      m_TwoFactorKeyCtrl->SetFocus();
    }
  } else {
    const StringX current = tostringx(m_TwoFactorKeyCtrl->GetValue());
    if (current.empty()) {
      m_ViewTotpBtn->Enable(false);
      return;
    }
    m_twoFactorKey = current;
    m_isTotpKeyHidden = true;
    m_TwoFactorKeyCtrl->ChangeValue(_("[Hidden]"));
    m_TwoFactorKeyCtrl->SetEditable(false);
    m_TwoFactorKeyCtrl->Enable(false);
    m_ViewTotpBtn->SetLabel(_("View"));
    m_ViewTotpBtn->Enable(true);
  }
  UpdateTotpDisplay();
}

void AddEditPropSheet::OnCopyTotpClick(wxCommandEvent& WXUNUSED(event))
{
  const StringX key = GetEffectiveTotpKey();
  if (key.empty()) {
    return;
  }
  time_t timeNow = 0;
  double ratioExpired = 0.0;
  PWSTotp::GetCurrentTotpIntervalInformation(
      PWSTotp::TOTP_DEFAULT_TIME_STEP_SECONDS, 0, timeNow, ratioExpired);
  uint32_t codeNum = PWSTotp::TOTP_INVALID_AUTH_CODE;
  const PWSTotp::TOTP_Result rc = PWSTotp::GenerateTotpCodeAtTime(key, timeNow, codeNum);
  if (rc == PWSTotp::Success) {
    PWSclipboard::GetInstance()->SetData(PWSTotp::TotpCodeToString(codeNum));
  } else {
    wxMessageBox(wxString(PWSTotp::GetTotpErrorString(rc)),
                 _("TOTP Error"), wxOK | wxICON_ERROR, this);
  }
}

void AddEditPropSheet::OnTotpQrClick(wxCommandEvent& WXUNUSED(event))
{
  if (!HasQRCode()) {
    return;
  }
  const StringX key = GetEffectiveTotpKey();
  wxTextCtrl *titleCtrl = wxDynamicCast(FindWindow(ID_TEXTCTRL5), wxTextCtrl);
  const StringX title = (titleCtrl != NULL) ? tostringx(titleCtrl->GetValue()) : m_item.GetTitle();
  const StringX user = (m_UsernameCtrl != NULL) ? tostringx(m_UsernameCtrl->GetValue()) : m_item.GetUser();

  StringX uri;
  const PWSTotp::TOTP_Result rc = PWSTotp::BuildOtpAuthUri(key, title, user, uri);
  if (rc != PWSTotp::Success) {
    wxMessageBox(wxString(PWSTotp::GetTotpErrorString(rc)),
                 _("TOTP Error"), wxOK | wxICON_ERROR, this);
    return;
  }
#ifndef NO_QR
  const wxString caption = title.empty()
      ? wxString(_("TOTP QR Code"))
      : wxString(_("TOTP QR Code - ")) + towxstring(title);
  PWSQRCodeDlg dlg(this, uri, caption);
  dlg.ShowModal();
#endif
}

void AddEditPropSheet::OnTotpKeyChanged(wxCommandEvent& event)
{
  if (!m_isTotpKeyHidden && m_TwoFactorKeyCtrl != NULL) {
    const StringX rawVal = tostringx(m_TwoFactorKeyCtrl->GetValue());
    if (PWSTotp::IsOtpAuthUri(rawVal)) {
      StringX extracted;
      if (PWSTotp::ExtractSecretFromOtpAuthUri(rawVal, extracted) == PWSTotp::Success) {
        m_TwoFactorKeyCtrl->ChangeValue(extracted.c_str());
      }
    }
    if (m_ViewTotpBtn != NULL) {
      m_ViewTotpBtn->Enable(!m_TwoFactorKeyCtrl->GetValue().IsEmpty());
    }
    UpdateTotpDisplay();
  }
  event.Skip();
}

void AddEditPropSheet::OnTotpTimer(wxTimerEvent& WXUNUSED(event))
{
  UpdateTotpDisplay();
}

void AddEditPropSheet::ApplyNotesFont()
{
  if (m_noteTX == NULL) {
    return;
  }
  const wxFont font = m_isNotesMono
      ? GetNotesMonoFont(m_defaultNotesFont)
      : GetNotesNormalFont(m_defaultNotesFont);
  if (font.IsOk()) {
    m_noteTX->SetFont(font);
    m_noteTX->Refresh();
  }
}

void AddEditPropSheet::OnNotesMonoToggle(wxCommandEvent& WXUNUSED(event))
{
  if (m_NotesMonoBtn == NULL) {
    return;
  }
  m_isNotesMono = m_NotesMonoBtn->GetValue();
  PWSprefs::GetInstance()->SetPref(PWSprefs::NotesMonospace, m_isNotesMono);
  ApplyNotesFont();
}

void AddEditPropSheet::OnSize(wxSizeEvent& event)
{
  if (IsShown() && !IsIconized()) {
    const wxSize sz = GetSize();
    if (sz.GetWidth() > 0 && sz.GetHeight() > 0) {
      m_savedSize = sz;
    }
  }
  event.Skip();
}

void AddEditPropSheet::RestoreDialogSize()
{
  PWSprefs *prefs = PWSprefs::GetInstance();
  const int savedW = static_cast<int>(prefs->GetPref(PWSprefs::AddEditDlgWidth));
  const int savedH = static_cast<int>(prefs->GetPref(PWSprefs::AddEditDlgHeight));
  if (savedW <= 0 || savedH <= 0) {
    return;
  }
  const wxSize minSz = GetEffectiveMinSize();
  const wxRect displayRect = wxGetClientDisplayRect();
  int w = std::max(savedW, minSz.GetWidth());
  int h = std::max(savedH, minSz.GetHeight());
  if (displayRect.GetWidth() > 0 && displayRect.GetHeight() > 0) {
    w = std::min(w, displayRect.GetWidth());
    h = std::min(h, displayRect.GetHeight());
  }
  SetSize(wxSize(w, h));
}

void AddEditPropSheet::SaveDialogSize() const
{
  PWSprefs *prefs = PWSprefs::GetInstance();
  wxSize sz = m_savedSize;
  if (sz == wxDefaultSize && !IsIconized()) {
    sz = GetSize();
  }
  if (sz.GetWidth() > 0 && sz.GetHeight() > 0) {
    prefs->SetPref(PWSprefs::AddEditDlgWidth, static_cast<unsigned int>(sz.GetWidth()));
    prefs->SetPref(PWSprefs::AddEditDlgHeight, static_cast<unsigned int>(sz.GetHeight()));
  }
  SaveAttachmentColumnWidths();
  prefs->SaveApplicationPreferences();
}

namespace {

constexpr int kAttListColCount = 5;

wxString FormatByteSize(uint64_t bytes)
{
  if (bytes < 1024ULL) {
    return wxString::Format(wxT("%llu B"), static_cast<unsigned long long>(bytes));
  }
  if (bytes < 1024ULL * 1024ULL) {
    return wxString::Format(wxT("%.1f KiB"), static_cast<double>(bytes) / 1024.0);
  }
  return wxString::Format(wxT("%.2f MiB"), static_cast<double>(bytes) / (1024.0 * 1024.0));
}

wxString FormatSignedDelta(int64_t delta)
{
  if (delta > 0) {
    return wxString::Format(wxT("+%lld"), static_cast<long long>(delta));
  }
  return wxString::Format(wxT("%lld"), static_cast<long long>(delta));
}

wxString FormatRecordedHashNames(const PWSAttachment::AttachmentMetadata &meta)
{
  wxString out;
  const auto add = [&out](const wxString &name) {
    if (!out.IsEmpty()) {
      out += wxT(", ");
    }
    out += name;
  };
  if (meta.hasSha256)  add(wxT("SHA-256"));
  if (meta.hasBlake2b) add(wxT("BLAKE2b"));
  if (meta.hasBlake3)  add(wxT("BLAKE3"));
  return out.IsEmpty() ? wxString(_("None")) : out;
}

} // namespace

void AddEditPropSheet::RestoreAttachmentColumnWidths()
{
  if (m_attListCtrl == nullptr || m_attListCtrl->GetColumnCount() < kAttListColCount) {
    return;
  }

  const std::array<wxString, kAttListColCount> headers = {
      _("Filename"), _("Size"), _("Text Metrics"), _("Hashes"), _("Source Path")};
  const std::array<int, kAttListColCount> baseDips = {220, 95, 185, 190, 260};

  std::array<int, kAttListColCount> widths{};
  for (int i = 0; i < kAttListColCount; ++i) {
    int textW = 0;
    int textH = 0;
    m_attListCtrl->GetTextExtent(headers[static_cast<size_t>(i)], &textW, &textH);
    widths[static_cast<size_t>(i)] =
        std::max(FromDIP(baseDips[static_cast<size_t>(i)]), textW + FromDIP(32));
  }

  const StringX savedPref = PWSprefs::GetInstance()->GetPref(PWSprefs::AttListColWidths);
  if (!savedPref.empty()) {
    const std::wstring s(savedPref.c_str());
    std::wstringstream wss(s);
    std::wstring token;
    int col = 0;
    const int minColW = FromDIP(40);
    while (col < kAttListColCount && std::getline(wss, token, L',')) {
      long parsed = 0;
      if (wxString(token).ToLong(&parsed) && parsed >= minColW && parsed <= 4096) {
        widths[static_cast<size_t>(col)] = static_cast<int>(parsed);
      }
      ++col;
    }
  }

  for (int i = 0; i < kAttListColCount; ++i) {
    m_attListCtrl->SetColumnWidth(i, widths[static_cast<size_t>(i)]);
  }
}

void AddEditPropSheet::SaveAttachmentColumnWidths() const
{
  if (m_attListCtrl == nullptr || m_attListCtrl->GetColumnCount() < kAttListColCount) {
    return;
  }

  std::wostringstream oss;
  for (int i = 0; i < kAttListColCount; ++i) {
    const int w = m_attListCtrl->GetColumnWidth(i);
    if (w <= 0) {
      return;
    }
    if (i > 0) {
      oss << L',';
    }
    oss << w;
  }
  PWSprefs::GetInstance()->SetPref(PWSprefs::AttListColWidths, StringX(oss.str().c_str()));
}

void AddEditPropSheet::OnAttColEndDrag(wxListEvent &event)
{
  SaveAttachmentColumnWidths();
  PWSprefs::GetInstance()->SaveApplicationPreferences();
  event.Skip();
}

long AddEditPropSheet::GetSelectedAttachmentIndex() const
{
  if (m_attListCtrl == nullptr) {
    return -1;
  }
  return m_attListCtrl->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

void AddEditPropSheet::RefreshAttachmentsList()
{
  if (m_attListCtrl == nullptr) {
    return;
  }

  m_attListCtrl->DeleteAllItems();
  for (size_t i = 0; i < m_attachments.size(); ++i) {
    const PWSAttachment::AttachmentMetadata &meta = m_attachments[i].meta;
    const long row = m_attListCtrl->InsertItem(static_cast<long>(i), wxString(meta.filename));
    m_attListCtrl->SetItem(row, 1, FormatByteSize(meta.size));
    if (meta.isUtf8Text) {
      m_attListCtrl->SetItem(
          row, 2,
          wxString::Format(_("%llu lines, %llu words"),
                           static_cast<unsigned long long>(meta.lineCount),
                           static_cast<unsigned long long>(meta.wordCount)));
    } else {
      m_attListCtrl->SetItem(row, 2, _("Binary"));
    }
    m_attListCtrl->SetItem(row, 3, FormatRecordedHashNames(meta));
    m_attListCtrl->SetItem(row, 4,
                           meta.sourcePath.empty() ? wxString(_("(not recorded)"))
                                                   : wxString(meta.sourcePath));
  }

  if (m_attachmentsPageIdx < GetBookCtrl()->GetPageCount()) {
    const wxString label = m_attachments.empty()
        ? wxString(_("Attachments"))
        : wxString::Format(_("Attachments (%zu)"), m_attachments.size());
    GetBookCtrl()->SetPageText(m_attachmentsPageIdx, label);
  }

  UpdateAttachmentControls();
}

void AddEditPropSheet::UpdateAttachmentControls()
{
  const bool editable = (m_type != VIEW && !m_core.IsReadOnly());
  if (m_attAddBtn != nullptr) {
    m_attAddBtn->Enable(editable);
  }

  const long sel = GetSelectedAttachmentIndex();
  const bool hasSel = (sel >= 0 && static_cast<size_t>(sel) < m_attachments.size());
  if (m_attSaveBtn != nullptr) {
    m_attSaveBtn->Enable(hasSel);
  }
  if (m_attRemoveBtn != nullptr) {
    m_attRemoveBtn->Enable(editable && hasSel);
  }

  if (hasSel) {
    const PWSAttachment::AttachmentMetadata &meta = m_attachments[static_cast<size_t>(sel)].meta;
    if (m_attRefreshBtn != nullptr) {
      m_attRefreshBtn->Enable(editable && !meta.sourcePath.empty());
    }
    if (m_attPreviewBtn != nullptr) {
      m_attPreviewBtn->Enable(meta.isUtf8Text &&
                              meta.size <= PWSAttachment::kMaxPreviewTextBytes);
    }
    const bool hasAnyHash = meta.hasSha256 || meta.hasBlake2b || meta.hasBlake3;
    if (m_attCopyHashesBtn != nullptr) {
      m_attCopyHashesBtn->Enable(hasAnyHash);
    }
    if (m_attDetailsLabel != nullptr) {
      wxString details;
      if (!meta.sourcePath.empty()) {
        details << wxT("Source:  ") << wxString(meta.sourcePath) << wxT("\n");
      }
      if (meta.hasSha256) {
        details << wxT("SHA-256: ") << wxString::FromAscii(meta.Sha256Hex().c_str()) << wxT("\n");
      }
      if (meta.hasBlake2b) {
        details << wxT("BLAKE2b: ") << wxString::FromAscii(meta.Blake2bHex().c_str()) << wxT("\n");
      }
      if (meta.hasBlake3) {
        details << wxT("BLAKE3:  ") << wxString::FromAscii(meta.Blake3Hex().c_str()) << wxT("\n");
      }
      if (!hasAnyHash) {
        details << _("No searchable hashes recorded for this attachment.");
      } else {
        details.Trim(true);
      }
      m_attDetailsLabel->SetLabel(details);
    }
  } else {
    if (m_attRefreshBtn != nullptr) {
      m_attRefreshBtn->Enable(false);
    }
    if (m_attPreviewBtn != nullptr) {
      m_attPreviewBtn->Enable(false);
    }
    if (m_attCopyHashesBtn != nullptr) {
      m_attCopyHashesBtn->Enable(false);
    }
    if (m_attDetailsLabel != nullptr) {
      m_attDetailsLabel->SetLabel(wxEmptyString);
    }
  }
}

void AddEditPropSheet::OnAttSelectionChanged(wxListEvent & /*event*/)
{
  UpdateAttachmentControls();
}

void AddEditPropSheet::OnAttItemActivated(wxListEvent & /*event*/)
{
  const long sel = GetSelectedAttachmentIndex();
  if (sel >= 0 && static_cast<size_t>(sel) < m_attachments.size()) {
    const PWSAttachment::AttachmentMetadata &meta = m_attachments[static_cast<size_t>(sel)].meta;
    if (meta.isUtf8Text && meta.size <= PWSAttachment::kMaxPreviewTextBytes) {
      wxCommandEvent dummy;
      OnAttPreviewClick(dummy);
    }
  }
}

void AddEditPropSheet::OnAttAddClick(wxCommandEvent & /*event*/)
{
  if (m_type == VIEW || m_core.IsReadOnly()) {
    return;
  }
  if (m_attachments.size() >= PWSAttachment::kMaxAttachmentsPerEntry) {
    wxMessageBox(_("Maximum number of attachments per entry has been reached."),
                 _("Attachment Limit"), wxOK | wxICON_WARNING, this);
    return;
  }

  wxFileDialog fd(this, _("Select File to Attach"), wxEmptyString, wxEmptyString,
                  wxFileSelectorDefaultWildcardStr, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (fd.ShowModal() != wxID_OK) {
    return;
  }

  PWSprefs *prefs = PWSprefs::GetInstance();
  const uint64_t maxMiB = std::clamp<uint64_t>(
      prefs->GetPref(PWSprefs::AttachmentMaxSizeMiB), 1ULL, 100ULL);
  PWSAttachment::HashOptions hopt;
  hopt.recordSha256 = prefs->GetPref(PWSprefs::AttachmentRecordSha256);
  hopt.recordBlake2b = prefs->GetPref(PWSprefs::AttachmentRecordBlake2b);
  hopt.recordBlake3 = prefs->GetPref(PWSprefs::AttachmentRecordBlake3);

  PWSAttachment::AttachmentItem item;
  std::wstring err;
  const std::filesystem::path srcPath(fd.GetPath().wc_str());
  if (!PWSAttachment::LoadAttachmentFromFile(srcPath, maxMiB * 1024ULL * 1024ULL,
                                             hopt, item, err)) {
    wxMessageBox(wxString(err), _("Attach File Failed"), wxOK | wxICON_ERROR, this);
    return;
  }

  m_attachments.push_back(std::move(item));
  m_attachmentsModified = true;
  RefreshAttachmentsList();
  m_attListCtrl->SetItemState(static_cast<long>(m_attachments.size() - 1),
                              wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
}

void AddEditPropSheet::OnAttRefreshClick(wxCommandEvent & /*event*/)
{
  if (m_type == VIEW || m_core.IsReadOnly()) {
    return;
  }
  const long sel = GetSelectedAttachmentIndex();
  if (sel < 0 || static_cast<size_t>(sel) >= m_attachments.size()) {
    return;
  }

  const PWSAttachment::AttachmentItem &oldAtt = m_attachments[static_cast<size_t>(sel)];
  if (oldAtt.meta.sourcePath.empty()) {
    wxMessageBox(_("No original file path is stored for this attachment."),
                 _("Refresh Unavailable"), wxOK | wxICON_INFORMATION, this);
    return;
  }

  PWSprefs *prefs = PWSprefs::GetInstance();
  const uint64_t maxMiB = std::clamp<uint64_t>(
      prefs->GetPref(PWSprefs::AttachmentMaxSizeMiB), 1ULL, 100ULL);
  PWSAttachment::HashOptions hopt;
  hopt.recordSha256 = oldAtt.meta.hasSha256 ||
                      prefs->GetPref(PWSprefs::AttachmentRecordSha256);
  hopt.recordBlake2b = oldAtt.meta.hasBlake2b ||
                       prefs->GetPref(PWSprefs::AttachmentRecordBlake2b);
  hopt.recordBlake3 = oldAtt.meta.hasBlake3 ||
                      prefs->GetPref(PWSprefs::AttachmentRecordBlake3);

  PWSAttachment::AttachmentItem newAtt;
  std::wstring err;
  const wxCharBuffer srcUtf8 = wxString(oldAtt.meta.sourcePath).ToUTF8();
  const std::filesystem::path srcPath(srcUtf8.data() != nullptr ? std::string(srcUtf8.data(), srcUtf8.length())
                                                                : std::string{});
  if (!PWSAttachment::LoadAttachmentFromFile(srcPath, maxMiB * 1024ULL * 1024ULL,
                                             hopt, newAtt, err)) {
    wxMessageBox(
        wxString::Format(_("Unable to reload attachment from:\n%ls\n\n%ls"),
                         oldAtt.meta.sourcePath.c_str(), err.c_str()),
        _("Refresh from Disk Failed"), wxOK | wxICON_ERROR, this);
    return;
  }

  const PWSAttachment::AttachmentDiff diff =
      PWSAttachment::CompareAttachments(oldAtt, newAtt);
  if (diff.identical) {
    wxMessageBox(
        wxString::Format(_("The file on disk is identical to the stored attachment.\n\nSource: %ls"),
                         oldAtt.meta.sourcePath.c_str()),
        _("No Changes Detected"), wxOK | wxICON_INFORMATION, this);
    return;
  }

  wxString msg;
  msg << wxString::Format(_("File: %ls\nSource: %ls\n\n"),
                          oldAtt.meta.filename.c_str(),
                          oldAtt.meta.sourcePath.c_str());
  msg << wxString::Format(
      _("Size: %ls (%llu B) \u2192 %ls (%llu B) (%ls B)\n"),
      FormatByteSize(diff.oldSize).wc_str(),
      static_cast<unsigned long long>(diff.oldSize),
      FormatByteSize(diff.newSize).wc_str(),
      static_cast<unsigned long long>(diff.newSize),
      FormatSignedDelta(diff.sizeDelta).wc_str());

  if (diff.oldIsText && diff.newIsText) {
    msg << wxString::Format(
        _("Lines: %llu \u2192 %llu (%ls)\n"),
        static_cast<unsigned long long>(diff.oldLines),
        static_cast<unsigned long long>(diff.newLines),
        FormatSignedDelta(diff.lineDelta).wc_str());
    msg << wxString::Format(
        _("Words: %llu \u2192 %llu (%ls)\n"),
        static_cast<unsigned long long>(diff.oldWords),
        static_cast<unsigned long long>(diff.newWords),
        FormatSignedDelta(diff.wordDelta).wc_str());
  } else if (!diff.oldIsText && diff.newIsText) {
    msg << wxString::Format(
        _("Type: Binary \u2192 UTF-8 Text (%llu lines, %llu words)\n"),
        static_cast<unsigned long long>(diff.newLines),
        static_cast<unsigned long long>(diff.newWords));
  } else if (diff.oldIsText && !diff.newIsText) {
    msg << wxString::Format(
        _("Type: UTF-8 Text (%llu lines, %llu words) \u2192 Binary\n"),
        static_cast<unsigned long long>(diff.oldLines),
        static_cast<unsigned long long>(diff.oldWords));
  } else {
    msg << _("Type: Binary\n");
  }

  if (diff.sizeDelta == 0 && diff.oldIsText == diff.newIsText &&
      diff.lineDelta == 0 && diff.wordDelta == 0) {
    msg << _("Content changed (integrity digest differs).\n");
  }

  msg << _("\nReplace the stored attachment with the file from disk?");

  if (wxMessageBox(msg, _("Refresh Attachment from Disk"),
                   wxYES_NO | wxICON_QUESTION, this) != wxYES) {
    return;
  }

  m_attachments[static_cast<size_t>(sel)].Clear();
  m_attachments[static_cast<size_t>(sel)] = std::move(newAtt);
  m_attachmentsModified = true;
  RefreshAttachmentsList();
  m_attListCtrl->SetItemState(sel, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
  m_attListCtrl->EnsureVisible(sel);
}

void AddEditPropSheet::OnAttSaveClick(wxCommandEvent & /*event*/)
{
  const long sel = GetSelectedAttachmentIndex();
  if (sel < 0 || static_cast<size_t>(sel) >= m_attachments.size()) {
    return;
  }

  const PWSAttachment::AttachmentItem &att = m_attachments[static_cast<size_t>(sel)];
  std::wstring suggestedName;
  if (!PWSAttachment::NormalizeAndSanitizeFilename(att.meta.filename, suggestedName)) {
    suggestedName = L"attachment";
  }

  wxString defaultDir;
  if (const char *home = std::getenv("HOME"); home != nullptr && home[0] == '/') {
    defaultDir = wxString::FromUTF8(home);
  }

  wxFileDialog fd(this, _("Save Attachment As"), defaultDir, wxString(suggestedName),
                  wxFileSelectorDefaultWildcardStr, wxFD_SAVE);
  if (fd.ShowModal() != wxID_OK) {
    return;
  }

  const std::filesystem::path destPath(fd.GetPath().wc_str());
  const PWSAttachment::SaveCheckResult check = PWSAttachment::InspectSaveDestination(destPath);
  if (check.decision == PWSAttachment::SavePolicyDecision::Blocked) {
    wxMessageBox(wxString(check.reason), _("Save Blocked"), wxOK | wxICON_ERROR, this);
    return;
  }

  bool allowOutsideOrRemote = false;
  if (check.decision == PWSAttachment::SavePolicyDecision::NeedsConfirmation) {
    const wxString msg = wxString::Format(
        _("%ls\n\nTarget: %ls\n\nAre you sure you want to save an unencrypted copy of this attachment here?"),
        check.reason.c_str(), fd.GetPath().wc_str());
    if (wxMessageBox(msg, _("Confirm Save Location"),
                     wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES) {
      return;
    }
    allowOutsideOrRemote = true;
  }

  bool allowOverwrite = false;
  if (check.targetExists) {
    const wxString msg = wxString::Format(
        _("File already exists:\n%ls\n\nOverwrite it?"), fd.GetPath().wc_str());
    if (wxMessageBox(msg, _("Confirm Overwrite"),
                     wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES) {
      return;
    }
    allowOverwrite = true;
  }

  std::wstring err;
  if (!PWSAttachment::SaveAttachmentVerified(att, destPath, allowOutsideOrRemote,
                                             allowOverwrite, err)) {
    wxMessageBox(wxString(err), _("Save Failed"), wxOK | wxICON_ERROR, this);
    return;
  }

  wxMessageBox(
      wxString::Format(_("Saved securely (mode 0600, integrity verified):\n%ls"),
                       fd.GetPath().wc_str()),
      _("Attachment Saved"), wxOK | wxICON_INFORMATION, this);
}

void AddEditPropSheet::OnAttPreviewClick(wxCommandEvent & /*event*/)
{
  const long sel = GetSelectedAttachmentIndex();
  if (sel < 0 || static_cast<size_t>(sel) >= m_attachments.size()) {
    return;
  }

  const PWSAttachment::AttachmentItem &att = m_attachments[static_cast<size_t>(sel)];
  if (!att.meta.isUtf8Text || att.meta.size > PWSAttachment::kMaxPreviewTextBytes) {
    wxMessageBox(_("In-memory preview is only available for UTF-8 text attachments up to 1 MiB."),
                 _("Preview Unavailable"), wxOK | wxICON_INFORMATION, this);
    return;
  }

  if (!att.VerifyIntegrity()) {
    wxMessageBox(_("Attachment integrity check failed."),
                 _("Integrity Error"), wxOK | wxICON_ERROR, this);
    return;
  }

  wxString previewText;
  if (!att.data.empty()) {
    previewText = wxString::FromUTF8(reinterpret_cast<const char *>(att.data.data()),
                                     att.data.size());
  }

  PWSprefs *prefs = PWSprefs::GetInstance();
  const int savedW = static_cast<int>(prefs->GetPref(PWSprefs::AttPreviewDlgWidth));
  const int savedH = static_cast<int>(prefs->GetPref(PWSprefs::AttPreviewDlgHeight));
  wxSize initialSize = FromDIP(wxSize(720, 520));
  if (savedW > 0 && savedH > 0) {
    initialSize = wxSize(savedW, savedH);
  }
  const wxSize minSize = FromDIP(wxSize(360, 240));
  const wxRect displayRect = wxGetClientDisplayRect();
  initialSize.SetWidth(std::max(initialSize.GetWidth(), minSize.GetWidth()));
  initialSize.SetHeight(std::max(initialSize.GetHeight(), minSize.GetHeight()));
  if (displayRect.GetWidth() > 0 && displayRect.GetHeight() > 0) {
    initialSize.SetWidth(std::min(initialSize.GetWidth(), displayRect.GetWidth()));
    initialSize.SetHeight(std::min(initialSize.GetHeight(), displayRect.GetHeight()));
  }

  wxDialog dlg(this, wxID_ANY,
               wxString::Format(_("Preview: %ls"), att.meta.filename.c_str()),
               wxDefaultPosition, initialSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  dlg.SetMinSize(minSize);
  wxSize trackedSize = initialSize;
  dlg.Bind(wxEVT_SIZE, [&dlg, &trackedSize](wxSizeEvent &evt) {
    if (dlg.IsShown() && !dlg.IsIconized()) {
      const wxSize sz = dlg.GetSize();
      if (sz.GetWidth() > 0 && sz.GetHeight() > 0) {
        trackedSize = sz;
      }
    }
    evt.Skip();
  });
  wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);

  wxStaticText *infoLbl = new wxStaticText(
      &dlg, wxID_ANY,
      wxString::Format(_("%ls — %llu lines, %llu words (read-only in-memory preview)"),
                       FormatByteSize(att.meta.size).wc_str(),
                       static_cast<unsigned long long>(att.meta.lineCount),
                       static_cast<unsigned long long>(att.meta.wordCount)));
  sizer->Add(infoLbl, 0, wxALL | wxEXPAND, 8);

  wxTextCtrl *textCtrl = new wxTextCtrl(
      &dlg, wxID_ANY, previewText, wxDefaultPosition, wxDefaultSize,
      wxTE_MULTILINE | wxTE_READONLY | wxHSCROLL);
  wxFont monoFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE));
  textCtrl->SetFont(monoFont);
  sizer->Add(textCtrl, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);

  wxBoxSizer *btnSizer = new wxBoxSizer(wxHORIZONTAL);
  wxButton *copyBtn = new wxButton(&dlg, wxID_ANY, _("Copy Text to Clipboard"));
  copyBtn->Bind(wxEVT_BUTTON, [&att](wxCommandEvent &) {
    wxString wxTxt;
    if (!att.data.empty()) {
      wxTxt = wxString::FromUTF8(reinterpret_cast<const char *>(att.data.data()),
                                 att.data.size());
    }
    StringX sx = tostringx(wxTxt);
    PWSclipboard::GetInstance()->SetData(sx);
    if (!sx.empty()) {
      sodium_memzero(&sx[0], sx.size() * sizeof(StringX::value_type));
    }
  });
  btnSizer->Add(copyBtn, 0, wxRIGHT, 8);
  btnSizer->AddStretchSpacer(1);
  wxButton *closeBtn = new wxButton(&dlg, wxID_CLOSE, _("Close"));
  closeBtn->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent &) { dlg.EndModal(wxID_CLOSE); });
  btnSizer->Add(closeBtn, 0, 0, 0);
  sizer->Add(btnSizer, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);

  dlg.SetSizer(sizer);
  dlg.SetSize(initialSize);
  dlg.CentreOnParent();
  dlg.ShowModal();
  if (trackedSize.GetWidth() > 0 && trackedSize.GetHeight() > 0) {
    prefs->SetPref(PWSprefs::AttPreviewDlgWidth,
                   static_cast<unsigned int>(trackedSize.GetWidth()));
    prefs->SetPref(PWSprefs::AttPreviewDlgHeight,
                   static_cast<unsigned int>(trackedSize.GetHeight()));
    prefs->SaveApplicationPreferences();
  }
  textCtrl->ChangeValue(wxEmptyString);
}

void AddEditPropSheet::OnAttCopyHashesClick(wxCommandEvent & /*event*/)
{
  const long sel = GetSelectedAttachmentIndex();
  if (sel < 0 || static_cast<size_t>(sel) >= m_attachments.size()) {
    return;
  }

  const PWSAttachment::AttachmentMetadata &meta = m_attachments[static_cast<size_t>(sel)].meta;
  wxString text;
  if (meta.hasSha256) {
    text << wxT("SHA-256: ") << wxString::FromAscii(meta.Sha256Hex().c_str()) << wxT("\n");
  }
  if (meta.hasBlake2b) {
    text << wxT("BLAKE2b: ") << wxString::FromAscii(meta.Blake2bHex().c_str()) << wxT("\n");
  }
  if (meta.hasBlake3) {
    text << wxT("BLAKE3: ") << wxString::FromAscii(meta.Blake3Hex().c_str()) << wxT("\n");
  }
  text.Trim(true);
  if (!text.IsEmpty()) {
    PWSclipboard::GetInstance()->SetData(tostringx(text));
  }
}

void AddEditPropSheet::OnAttRemoveClick(wxCommandEvent & /*event*/)
{
  if (m_type == VIEW || m_core.IsReadOnly()) {
    return;
  }
  const long sel = GetSelectedAttachmentIndex();
  if (sel < 0 || static_cast<size_t>(sel) >= m_attachments.size()) {
    return;
  }

  const wxString fname(m_attachments[static_cast<size_t>(sel)].meta.filename);
  if (wxMessageBox(wxString::Format(_("Remove attachment \"%ls\"?"), fname.wc_str()),
                   _("Confirm Remove Attachment"),
                   wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
    return;
  }

  m_attachments[static_cast<size_t>(sel)].Clear();
  m_attachments.erase(m_attachments.begin() + sel);
  m_attachmentsModified = true;
  RefreshAttachmentsList();
}


