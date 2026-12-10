/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file ManagePwdPolicies.cpp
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
////@end includes

#include <algorithm>
#include <tuple>

#include "IconProvider.h"
#include "ManagePwdPolicies.h"
#include "PasswordPolicy.h"
#include "pwsclip.h"
#include "core/PWCharPool.h"
#include "./wxutils.h"

////@begin XPM images
////@end XPM images


/*!
 * CManagePasswordPolicies type definition
 */

IMPLEMENT_CLASS( CManagePasswordPolicies, wxDialog )


/*!
 * CManagePasswordPolicies event table definition
 */

BEGIN_EVENT_TABLE( CManagePasswordPolicies, wxDialog )

////@begin CManagePasswordPolicies event table entries
  EVT_GRID_SELECT_CELL( CManagePasswordPolicies::OnSelectCell )

  EVT_BUTTON( wxID_NEW, CManagePasswordPolicies::OnNewClick )

  EVT_BUTTON( ID_EDIT_PP, CManagePasswordPolicies::OnEditPpClick )

  EVT_BUTTON( wxID_DELETE, CManagePasswordPolicies::OnDeleteClick )

  EVT_BUTTON( ID_LIST, CManagePasswordPolicies::OnListClick )

  EVT_BUTTON( wxID_UNDO, CManagePasswordPolicies::OnUndoClick )

  EVT_BUTTON( wxID_REDO, CManagePasswordPolicies::OnRedoClick )

  EVT_BUTTON( ID_GENERATE_PASSWORD, CManagePasswordPolicies::OnGeneratePasswordClick )

  EVT_BUTTON( ID_BITMAPBUTTON, CManagePasswordPolicies::OnCopyPasswordClick )

  EVT_BUTTON( wxID_OK, CManagePasswordPolicies::OnOkClick )

  EVT_BUTTON( wxID_CANCEL, CManagePasswordPolicies::OnCancelClick )

  EVT_BUTTON( wxID_HELP, CManagePasswordPolicies::OnHelpClick )

////@end CManagePasswordPolicies event table entries

END_EVENT_TABLE()


/*!
 * CManagePasswordPolicies constructor
 */


CManagePasswordPolicies::CManagePasswordPolicies( wxWindow* parent,  PWScore &core, wxWindowID id,
              const wxString& caption, const wxPoint& pos,
              const wxSize& size, long style )
: m_core(core), m_iundo_pos(-1), m_curPolRow(-1),
  m_iSortNamesIndex(0), m_iSortEntriesIndex(0),
  m_bSortNamesAscending(true), m_bSortEntriesAscending(true), m_bViewPolicy(true),
  m_resizingColumns(false)
{
  Init();
  Create(parent, id, caption, pos, size, style);
}


/*!
 * CManagePasswordPolicies creator
 */

bool CManagePasswordPolicies::Create( wxWindow* parent, wxWindowID id, const wxString& caption, const wxPoint& pos, const wxSize& size, long style )
{
////@begin CManagePasswordPolicies creation
  SetExtraStyle(wxWS_EX_BLOCK_EVENTS);
  wxDialog::Create( parent, id, caption, pos, size, style );

  CreateControls();
  if (GetSizer())
  {
    GetSizer()->SetSizeHints(this);
  }
  const wxSize preferredSize = FromDIP(wxSize(760, 580));
  const wxSize bestSize = GetBestSize();
  SetSize(wxSize(std::max(bestSize.GetWidth(), preferredSize.GetWidth()),
                 std::max(bestSize.GetHeight(), preferredSize.GetHeight())));
  Centre();
////@end CManagePasswordPolicies creation
  CallAfter([this]() {
    ResizePolicyNamesColumns();
    ResizePolicyDetailsColumns();
    ResizePolicyEntriesColumns();
  });
  return true;
}


/*!
 * CManagePasswordPolicies destructor
 */

CManagePasswordPolicies::~CManagePasswordPolicies()
{
////@begin CManagePasswordPolicies destruction
////@end CManagePasswordPolicies destruction
}


/*!
 * Member initialisation
 */

void CManagePasswordPolicies::Init()
{
////@begin CManagePasswordPolicies member initialisation
  m_PolicyNames = NULL;
  m_passwordCtrl = NULL;
  m_lowerTableDesc = NULL;
  m_PolicyDetails = NULL;
  m_PolicyEntries = NULL;
////@end CManagePasswordPolicies member initialisation
  m_MapPSWDPLC = m_core.GetPasswordPolicies();

  m_st_default_pp = PWSprefs::GetInstance()->GetDefaultPolicy();
}


/*!
 * Control creation for CManagePasswordPolicies
 */

void CManagePasswordPolicies::CreateControls()
{
////@begin CManagePasswordPolicies content construction
  CManagePasswordPolicies* itemDialog1 = this;

  wxBoxSizer* itemBoxSizer2 = new wxBoxSizer(wxVERTICAL);
  itemDialog1->SetSizer(itemBoxSizer2);

  wxStaticText* itemStaticText3 = new wxStaticText( itemDialog1, wxID_STATIC, _("Available Password Policies:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer2->Add(itemStaticText3, 0, wxALIGN_LEFT|wxLEFT|wxRIGHT|wxTOP, 5);

  wxBoxSizer* itemBoxSizer4 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer2->Add(itemBoxSizer4, 1, wxEXPAND|wxALL, 5);

  m_PolicyNames = new wxGrid( itemDialog1, ID_POLICYLIST, wxDefaultPosition, FromDIP(wxSize(380, 190)), wxSUNKEN_BORDER|wxHSCROLL|wxVSCROLL );
  m_PolicyNames->SetMinSize(FromDIP(wxSize(320, 160)));
  m_PolicyNames->CreateGrid(0, 2, wxGrid::wxGridSelectRows);
  ConfigureGridAppearance(m_PolicyNames);
  itemBoxSizer4->Add(m_PolicyNames, 1, wxEXPAND|wxALL, 5);

  wxBoxSizer* itemBoxSizer6 = new wxBoxSizer(wxVERTICAL);
  itemBoxSizer4->Add(itemBoxSizer6, 0, wxALIGN_TOP|wxALL, 5);

  wxGridSizer* itemGridSizer7 = new wxGridSizer(0, 2, 0, 0);
  itemBoxSizer6->Add(itemGridSizer7, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

  wxButton* itemButton8 = new wxButton( itemDialog1, wxID_NEW, _("&New"), wxDefaultPosition, wxDefaultSize, 0 );
  itemGridSizer7->Add(itemButton8, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton9 = new wxButton( itemDialog1, ID_EDIT_PP, _("Edit"), wxDefaultPosition, wxDefaultSize, 0 );
  itemGridSizer7->Add(itemButton9, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton10 = new wxButton( itemDialog1, wxID_DELETE, _("&Delete"), wxDefaultPosition, wxDefaultSize, 0 );
  itemGridSizer7->Add(itemButton10, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton11 = new wxButton( itemDialog1, ID_LIST, _("List"), wxDefaultPosition, wxDefaultSize, 0 );
  itemGridSizer7->Add(itemButton11, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton12 = new wxButton( itemDialog1, wxID_UNDO, _("&Undo"), wxDefaultPosition, wxDefaultSize, 0 );
  itemGridSizer7->Add(itemButton12, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxButton* itemButton13 = new wxButton( itemDialog1, wxID_REDO, _("&Redo"), wxDefaultPosition, wxDefaultSize, 0 );
  itemGridSizer7->Add(itemButton13, 0, wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxStaticBox* itemStaticBoxSizer14Static = new wxStaticBox(itemDialog1, wxID_STATIC, _("Test Selected Policy"));
  wxStaticBoxSizer* itemStaticBoxSizer14 = new wxStaticBoxSizer(itemStaticBoxSizer14Static, wxVERTICAL);
  itemBoxSizer6->Add(itemStaticBoxSizer14, 0, wxGROW|wxALL, 5);

  wxButton* itemButton15 = new wxButton( itemDialog1, ID_GENERATE_PASSWORD, _("Generate"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStaticBoxSizer14->Add(itemButton15, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

  wxBoxSizer* itemBoxSizer16 = new wxBoxSizer(wxHORIZONTAL);
  itemStaticBoxSizer14->Add(itemBoxSizer16, 0, wxGROW|wxALL, 5);

  m_passwordCtrl = new wxTextCtrl( itemDialog1, ID_PASSWORD_TXT, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer16->Add(m_passwordCtrl, 5, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  wxBitmapButton* itemBitmapButton18 = new wxBitmapButton(
      itemDialog1, ID_BITMAPBUTTON,
      IconProvider::GetIcon(IconProvider::IconId::CopyPassword, IconProvider::kFindBarIconPx),
      wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW);
  itemBitmapButton18->SetBitmapDisabled(
      IconProvider::GetIcon(IconProvider::IconId::CopyPassword, IconProvider::kFindBarIconPx,
                            IconProvider::IconTone::Disabled));
  if (CManagePasswordPolicies::ShowToolTips())
    itemBitmapButton18->SetToolTip(_("Copy Password to clipboard"));
  itemBoxSizer16->Add(itemBitmapButton18, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);

  m_lowerTableDesc = new wxStaticText( itemDialog1, wxID_STATIC, _("Selected policy details:"), wxDefaultPosition, wxDefaultSize, 0 );
  itemBoxSizer2->Add(m_lowerTableDesc, 0, wxALIGN_LEFT|wxLEFT|wxRIGHT|wxTOP, 5);

  wxBoxSizer* itemBoxSizer20 = new wxBoxSizer(wxHORIZONTAL);
  itemBoxSizer2->Add(itemBoxSizer20, 1, wxEXPAND|wxALL, 5);

  m_PolicyDetails = new wxGrid( itemDialog1, ID_POLICYPROPERTIES, wxDefaultPosition, FromDIP(wxSize(520, 200)), wxSUNKEN_BORDER|wxHSCROLL|wxVSCROLL );
  m_PolicyDetails->SetMinSize(FromDIP(wxSize(420, 170)));
  m_PolicyDetails->CreateGrid(0, 2, wxGrid::wxGridSelectRows);
  ConfigureGridAppearance(m_PolicyDetails);
  itemBoxSizer20->Add(m_PolicyDetails, 1, wxEXPAND|wxALL, 5);

  m_PolicyEntries = new wxGrid( itemDialog1, ID_POLICYENTRIES, wxDefaultPosition, FromDIP(wxSize(520, 200)), wxSUNKEN_BORDER|wxHSCROLL|wxVSCROLL );
  m_PolicyEntries->SetMinSize(FromDIP(wxSize(420, 170)));
  m_PolicyEntries->CreateGrid(0, 3, wxGrid::wxGridSelectRows);
  ConfigureGridAppearance(m_PolicyEntries);
  itemBoxSizer20->Add(m_PolicyEntries, 1, wxEXPAND|wxALL, 5);

  wxStdDialogButtonSizer* itemStdDialogButtonSizer23 = new wxStdDialogButtonSizer;

  itemBoxSizer2->Add(itemStdDialogButtonSizer23, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
  wxButton* itemButton24 = new wxButton( itemDialog1, wxID_OK, _("&OK"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStdDialogButtonSizer23->AddButton(itemButton24);

  wxButton* itemButton25 = new wxButton( itemDialog1, wxID_CANCEL, _("&Cancel"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStdDialogButtonSizer23->AddButton(itemButton25);

  wxButton* itemButton26 = new wxButton( itemDialog1, wxID_HELP, _("&Help"), wxDefaultPosition, wxDefaultSize, 0 );
  itemStdDialogButtonSizer23->AddButton(itemButton26);

  itemStdDialogButtonSizer23->Realize();

////@end CManagePasswordPolicies content construction

  if (m_core.IsReadOnly()) {
    FindWindow(wxID_NEW)->Enable(false);
    FindWindow(wxID_DELETE)->Enable(false);

    // Hide cancel button & change OK button text
    FindWindow(wxID_CANCEL)->Enable(false);
    FindWindow(wxID_CANCEL)->Show(false);

    FindWindow(wxID_OK)->SetLabel(_("Close"));
    FindWindow(ID_EDIT_PP)->SetLabel(_("View"));
  }

  // We have 2 lower grids, showing only one at a time (toggled via ID_LIST).
  m_PolicyNames->SetColLabelValue(0, _("Policy Name"));
  m_PolicyNames->SetColLabelValue(1, _("Use count"));

  m_PolicyDetails->SetColLabelValue(0, _("Policy Field"));
  m_PolicyDetails->SetColLabelValue(1, _("Value"));

  m_PolicyEntries->SetColLabelValue(0, _("Group"));
  m_PolicyEntries->SetColLabelValue(1, _("Title"));
  m_PolicyEntries->SetColLabelValue(2, _("User Name"));

  m_PolicyNames->Bind(wxEVT_SIZE, &CManagePasswordPolicies::OnPolicyNamesSize, this);
  m_PolicyDetails->Bind(wxEVT_SIZE, &CManagePasswordPolicies::OnPolicyDetailsSize, this);
  m_PolicyEntries->Bind(wxEVT_SIZE, &CManagePasswordPolicies::OnPolicyEntriesSize, this);

  UpdateNames();
  SelectPolicyRow(0);
  ShowPolicyDetails();

  m_PolicyNames->SetFocus();
}


/*!
 * Should we show tooltips?
 */

bool CManagePasswordPolicies::ShowToolTips()
{
  return true;
}

/*!
 * Get bitmap resources
 */

wxBitmap CManagePasswordPolicies::GetBitmapResource( const wxString& WXUNUSED(name) )
{
  // Bitmap retrieval
////@begin CManagePasswordPolicies bitmap retrieval
  return wxNullBitmap;
////@end CManagePasswordPolicies bitmap retrieval
}

/*!
 * Get icon resources
 */

wxIcon CManagePasswordPolicies::GetIconResource( const wxString& WXUNUSED(name) )
{
  // Icon retrieval
////@begin CManagePasswordPolicies icon retrieval
  return wxNullIcon;
////@end CManagePasswordPolicies icon retrieval
}

bool CManagePasswordPolicies::Show(bool show)
{
  if (m_bViewPolicy)
    ShowPolicyDetails();
  else
    ShowPolicyEntries();
  return wxDialog::Show(show);
}


static int GetGridAvailableWidth(wxGrid *grid)
{
  if (grid == NULL)
    return 0;
  int w = 0;
  if (grid->GetGridWindow() != NULL) {
    w = grid->GetGridWindow()->GetClientSize().GetWidth();
  }
  if (w <= 0) {
    w = grid->GetClientSize().GetWidth();
  }
  return w;
}

void CManagePasswordPolicies::ConfigureGridAppearance(wxGrid *grid)
{
  if (grid == NULL)
    return;

  grid->EnableEditing(false);
  grid->HideRowLabels();
  grid->DisableDragRowSize();
  grid->SetDefaultCellAlignment(wxALIGN_LEFT, wxALIGN_CENTRE);
  grid->SetColLabelAlignment(wxALIGN_LEFT, wxALIGN_CENTRE);
  grid->SetMargins(0, 0);

  wxClientDC dc(grid);
  dc.SetFont(grid->GetDefaultCellFont());
  const int cellTextH = std::max(dc.GetTextExtent(wxT("Ag")).GetHeight(),
                                 grid->GetCharHeight());

  dc.SetFont(grid->GetLabelFont());
  const int labelTextH = std::max(dc.GetTextExtent(wxT("Ag")).GetHeight(),
                                  grid->GetCharHeight());

  const int rowH = std::max(
      grid->GetDefaultRowSize(),
      std::max(cellTextH + FromDIP(12), FromDIP(28)));
  const int colLabelH = std::max(
      grid->GetColLabelSize(),
      std::max(labelTextH + FromDIP(14), FromDIP(30)));

  grid->SetRowMinimalAcceptableHeight(rowH);
  grid->SetDefaultRowSize(rowH, true);
  grid->SetColLabelSize(colLabelH);
}

int CManagePasswordPolicies::MeasureColContentWidth(wxGrid *grid, int col,
                                                    int minWidth) const
{
  if (grid == NULL || col < 0 || col >= grid->GetNumberCols())
    return minWidth;

  wxClientDC dc(grid);
  dc.SetFont(grid->GetLabelFont());
  int width = dc.GetTextExtent(grid->GetColLabelValue(col)).GetWidth();

  dc.SetFont(grid->GetDefaultCellFont());
  const int numRows = grid->GetNumberRows();
  for (int r = 0; r < numRows; ++r) {
    const int cellW = dc.GetTextExtent(grid->GetCellValue(r, col)).GetWidth();
    if (cellW > width)
      width = cellW;
  }

  return std::max(minWidth, width + FromDIP(24));
}

void CManagePasswordPolicies::ResizePolicyNamesColumns()
{
  if (m_resizingColumns || m_PolicyNames == NULL || m_PolicyNames->GetNumberCols() < 2)
    return;

  m_resizingColumns = true;
  const int col1W = MeasureColContentWidth(m_PolicyNames, 1, FromDIP(100));
  const int col0Min = MeasureColContentWidth(m_PolicyNames, 0, FromDIP(200));
  const int availW = GetGridAvailableWidth(m_PolicyNames) - FromDIP(2);
  const int col0W = std::max(col0Min, availW - col1W);

  if (m_PolicyNames->GetColSize(0) != col0W)
    m_PolicyNames->SetColSize(0, col0W);
  if (m_PolicyNames->GetColSize(1) != col1W)
    m_PolicyNames->SetColSize(1, col1W);
  m_resizingColumns = false;
}

void CManagePasswordPolicies::ResizePolicyDetailsColumns()
{
  if (m_resizingColumns || m_PolicyDetails == NULL || m_PolicyDetails->GetNumberCols() < 2)
    return;

  m_resizingColumns = true;
  const int col0W = MeasureColContentWidth(m_PolicyDetails, 0, FromDIP(200));
  const int col1Min = MeasureColContentWidth(m_PolicyDetails, 1, FromDIP(220));
  const int availW = GetGridAvailableWidth(m_PolicyDetails) - FromDIP(2);
  const int col1W = std::max(col1Min, availW - col0W);

  if (m_PolicyDetails->GetColSize(0) != col0W)
    m_PolicyDetails->SetColSize(0, col0W);
  if (m_PolicyDetails->GetColSize(1) != col1W)
    m_PolicyDetails->SetColSize(1, col1W);
  m_resizingColumns = false;
}

void CManagePasswordPolicies::ResizePolicyEntriesColumns()
{
  if (m_resizingColumns || m_PolicyEntries == NULL || m_PolicyEntries->GetNumberCols() < 3)
    return;

  m_resizingColumns = true;
  int col0W = MeasureColContentWidth(m_PolicyEntries, 0, FromDIP(120));
  int col1W = MeasureColContentWidth(m_PolicyEntries, 1, FromDIP(160));
  int col2W = MeasureColContentWidth(m_PolicyEntries, 2, FromDIP(140));
  const int availW = GetGridAvailableWidth(m_PolicyEntries) - FromDIP(2);
  const int totalW = col0W + col1W + col2W;
  if (availW > totalW) {
    const int extra = availW - totalW;
    const int add0 = (extra * 3) / 10;
    const int add1 = (extra * 4) / 10;
    const int add2 = extra - add0 - add1;
    col0W += add0;
    col1W += add1;
    col2W += add2;
  }

  if (m_PolicyEntries->GetColSize(0) != col0W)
    m_PolicyEntries->SetColSize(0, col0W);
  if (m_PolicyEntries->GetColSize(1) != col1W)
    m_PolicyEntries->SetColSize(1, col1W);
  if (m_PolicyEntries->GetColSize(2) != col2W)
    m_PolicyEntries->SetColSize(2, col2W);
  m_resizingColumns = false;
}

void CManagePasswordPolicies::OnPolicyNamesSize(wxSizeEvent &evt)
{
  evt.Skip();
  CallAfter([this]() { ResizePolicyNamesColumns(); });
}

void CManagePasswordPolicies::OnPolicyDetailsSize(wxSizeEvent &evt)
{
  evt.Skip();
  CallAfter([this]() { ResizePolicyDetailsColumns(); });
}

void CManagePasswordPolicies::OnPolicyEntriesSize(wxSizeEvent &evt)
{
  evt.Skip();
  CallAfter([this]() { ResizePolicyEntriesColumns(); });
}

void CManagePasswordPolicies::ShowPolicyDetails()
{
  if (m_PolicyDetails == NULL || m_PolicyEntries == NULL || m_lowerTableDesc == NULL)
    return;
  m_bViewPolicy = true;
  wxWindow *listBtn = FindWindow(ID_LIST);
  if (listBtn != NULL)
    listBtn->SetLabel(_("List"));
  m_lowerTableDesc->SetLabel(_("Selected policy details:"));
  UpdateDetails();
  m_PolicyDetails->Show();
  m_PolicyDetails->Enable(true);
  m_PolicyEntries->Hide();
  m_PolicyEntries->Enable(false);
  if (GetSizer() != NULL)
    GetSizer()->Layout();
  ResizePolicyDetailsColumns();
}

void CManagePasswordPolicies::ShowPolicyEntries()
{
  if (m_PolicyDetails == NULL || m_PolicyEntries == NULL || m_lowerTableDesc == NULL)
    return;
  m_bViewPolicy = false;
  wxWindow *listBtn = FindWindow(ID_LIST);
  if (listBtn != NULL)
    listBtn->SetLabel(_("Details"));
  m_lowerTableDesc->SetLabel(_("Entries using selected policy:"));
  UpdateEntries();
  m_PolicyEntries->Show();
  m_PolicyEntries->Enable(true);
  m_PolicyDetails->Hide();
  m_PolicyDetails->Enable(false);
  if (GetSizer() != NULL)
    GetSizer()->Layout();
  ResizePolicyEntriesColumns();
}

void CManagePasswordPolicies::UpdateNames()
{
  if (m_PolicyNames == NULL)
    return;

  if (m_PolicyNames->GetNumberRows() > 0)
    m_PolicyNames->DeleteRows(0, m_PolicyNames->GetNumberRows());

  // Add in the default policy as the first entry
  int nPos = 0;
  m_PolicyNames->AppendRows(1);
  m_PolicyNames->SetCellValue(nPos, 0, _("Default Policy"));
  m_PolicyNames->SetCellValue(nPos, 1, _("N/A"));
  m_PolicyNames->SetReadOnly(nPos, 0);
  m_PolicyNames->SetReadOnly(nPos, 1);

  // Add in all other policies in sorted order
  nPos++;
  for (PSWDPolicyMapCIter iter = m_MapPSWDPLC.begin(); iter != m_MapPSWDPLC.end(); ++iter) {
    m_PolicyNames->AppendRows(1);
    m_PolicyNames->SetCellValue(nPos, 0, iter->first.c_str());
    wxString useCount;
    if (iter->second.usecount != 0)
      useCount << iter->second.usecount;
    else
      useCount = _("Not used");
    m_PolicyNames->SetCellValue(nPos, 1, useCount);
    m_PolicyNames->SetReadOnly(nPos, 0);
    m_PolicyNames->SetReadOnly(nPos, 1);
    nPos++;
  }

  m_PolicyNames->AutoSizeRows(false);
  ResizePolicyNamesColumns();
}

static void wxRowPutter(int row, const stringT &name, const stringT &value,
                             void *table)
{
  // Callback function used by PWPolicy::Policy2Table
  wxGrid *tableControl = static_cast<wxGrid *>(table);
  if (tableControl == NULL || row < 0)
    return;
  if (row >= tableControl->GetNumberRows()) {
    tableControl->AppendRows(row - tableControl->GetNumberRows() + 1);
  }
  tableControl->SetCellValue(row, 0, name.c_str());
  tableControl->SetCellValue(row, 1, value.c_str());
  tableControl->SetReadOnly(row, 0);
  tableControl->SetReadOnly(row, 1);
}

int CManagePasswordPolicies::GetSelectedRow() const
{
  if (m_PolicyNames == NULL)
    return -1;
  const int numRows = m_PolicyNames->GetNumberRows();
  if (numRows <= 0)
    return -1;
  if (m_curPolRow >= 0 && m_curPolRow < numRows)
    return m_curPolRow;
  wxArrayInt ai = m_PolicyNames->GetSelectedRows();
  if (!ai.IsEmpty() && ai[0] >= 0 && ai[0] < numRows)
    return ai[0];
  return -1;
}

PWPolicy CManagePasswordPolicies::GetSelectedPolicy() const
{
  /*
    If first row or no row selected, then fill in with the database default,
    otherwise use the named entry
  */

  int row = GetSelectedRow();
  if (row > 0 && m_PolicyNames != NULL && row < m_PolicyNames->GetNumberRows()) {
    const wxString policyname = m_PolicyNames->GetCellValue(row, 0);

    PSWDPolicyMapCIter iter = m_MapPSWDPLC.find(tostringx(policyname));
    if (iter == m_MapPSWDPLC.end())
      return m_st_default_pp;

    return iter->second;
  } else {
    return m_st_default_pp;
  }
}

void CManagePasswordPolicies::UpdateDetails()
{
  if (m_PolicyDetails == NULL || m_PolicyNames == NULL)
    return;

  if (m_PolicyDetails->GetNumberRows() > 0)
    m_PolicyDetails->DeleteRows(0, m_PolicyDetails->GetNumberRows());

  // Update details table to reflect selected policy, if any
  if (GetSelectedRow() < 0)
    return;

  PWPolicy st_pp = GetSelectedPolicy();
  st_pp.Policy2Table(wxRowPutter, m_PolicyDetails);
  m_PolicyDetails->AutoSizeRows(false);
  ResizePolicyDetailsColumns();
}

void CManagePasswordPolicies::UpdateEntries()
{
  if (m_PolicyEntries == NULL || m_PolicyNames == NULL)
    return;

  if (m_PolicyEntries->GetNumberRows() > 0)
    m_PolicyEntries->DeleteRows(0, m_PolicyEntries->GetNumberRows());

  const int row = GetSelectedRow();
  if (row <= 0 || row >= m_PolicyNames->GetNumberRows())
    return;

  const StringX sxPolName = tostringx(m_PolicyNames->GetCellValue(row, 0));
  if (sxPolName.empty())
    return;

  std::vector<std::tuple<StringX, StringX, StringX>> entries;
  for (ItemListConstIter iter = m_core.GetEntryIter();
       iter != m_core.GetEntryEndIter(); ++iter) {
    const CItemData &ci = iter->second;
    if (!ci.IsDependent() && ci.GetPolicyName() == sxPolName) {
      entries.emplace_back(ci.GetGroup(), ci.GetTitle(), ci.GetUser());
    }
  }
  std::sort(entries.begin(), entries.end());

  int nPos = 0;
  for (const auto &entry : entries) {
    m_PolicyEntries->AppendRows(1);
    m_PolicyEntries->SetCellValue(nPos, 0, std::get<0>(entry).c_str());
    m_PolicyEntries->SetCellValue(nPos, 1, std::get<1>(entry).c_str());
    m_PolicyEntries->SetCellValue(nPos, 2, std::get<2>(entry).c_str());
    m_PolicyEntries->SetReadOnly(nPos, 0);
    m_PolicyEntries->SetReadOnly(nPos, 1);
    m_PolicyEntries->SetReadOnly(nPos, 2);
    nPos++;
  }
  m_PolicyEntries->AutoSizeRows(false);
  ResizePolicyEntriesColumns();
}

void CManagePasswordPolicies::UpdateSelectionUI()
{
  if (m_PolicyNames == NULL || m_PolicyDetails == NULL || m_PolicyEntries == NULL)
    return;

  const bool readOnly = m_core.IsReadOnly();
  const int row = GetSelectedRow();
  size_t usecount = 0;
  if (row > 0 && row < m_PolicyNames->GetNumberRows()) {
    const wxString policyname = m_PolicyNames->GetCellValue(row, 0);
    PSWDPolicyMapCIter iter = m_MapPSWDPLC.find(tostringx(policyname));
    if (iter != m_MapPSWDPLC.end())
      usecount = iter->second.usecount;
  }

  wxWindow *newBtn = FindWindow(wxID_NEW);
  if (newBtn != NULL)
    newBtn->Enable(!readOnly && m_MapPSWDPLC.size() < 255);

  wxWindow *editBtn = FindWindow(ID_EDIT_PP);
  if (editBtn != NULL)
    editBtn->Enable(row >= 0);

  wxWindow *delBtn = FindWindow(wxID_DELETE);
  if (delBtn != NULL)
    delBtn->Enable(!readOnly && row > 0 && usecount == 0);

  wxWindow *listBtn = FindWindow(ID_LIST);
  if (listBtn != NULL)
    listBtn->Enable(row > 0 && usecount > 0);

  wxWindow *undoBtn = FindWindow(wxID_UNDO);
  if (undoBtn != NULL)
    undoBtn->Enable(!readOnly && m_iundo_pos >= 0);

  wxWindow *redoBtn = FindWindow(wxID_REDO);
  if (redoBtn != NULL)
    redoBtn->Enable(!readOnly &&
                    m_iundo_pos < static_cast<int>(m_vchanges.size()) - 1);

  if (!m_bViewPolicy) {
    if (row <= 0 || usecount == 0) {
      ShowPolicyDetails();
    } else {
      UpdateEntries();
    }
  } else {
    UpdateDetails();
  }
}

void CManagePasswordPolicies::SelectPolicyRow(int row)
{
  if (m_PolicyNames == NULL)
    return;
  const int numRows = m_PolicyNames->GetNumberRows();
  if (numRows <= 0) {
    m_curPolRow = -1;
    UpdateSelectionUI();
    return;
  }
  if (row < 0)
    row = 0;
  else if (row >= numRows)
    row = numRows - 1;

  m_curPolRow = row;
  m_PolicyNames->SetGridCursor(row, 0);
  m_PolicyNames->SelectRow(row);
  UpdateSelectionUI();
}

void CManagePasswordPolicies::SelectPolicyByName(const wxString &polname, bool isDefault)
{
  if (m_PolicyNames == NULL)
    return;
  if (isDefault) {
    SelectPolicyRow(0);
    return;
  }
  const int numRows = m_PolicyNames->GetNumberRows();
  for (int row = 1; row < numRows; row++) {
    if (m_PolicyNames->GetCellValue(row, 0) == polname) {
      SelectPolicyRow(row);
      return;
    }
  }
  SelectPolicyRow(0);
}

void CManagePasswordPolicies::RecordChange(const PolicyChange &change)
{
  if (m_iundo_pos != static_cast<int>(m_vchanges.size()) - 1) {
    // Discard any previously undone changes when a new change is recorded
    const size_t keepCount =
        (m_iundo_pos < 0) ? 0u : static_cast<size_t>(m_iundo_pos) + 1u;
    m_vchanges.resize(keepCount);
  }
  m_vchanges.push_back(change);
  m_iundo_pos = static_cast<int>(m_vchanges.size()) - 1;
}

void CManagePasswordPolicies::ApplyPolicyEdit(const wxString &oldName,
                                              const wxString &newName,
                                              const PWPolicy &oldPol,
                                              const PWPolicy &newPol,
                                              bool isDefault,
                                              CPP_FLAGS mode)
{
  PolicyChange change;
  change.flags = mode;
  change.is_default = isDefault;
  change.old_name = tostringx(oldName);
  change.name = tostringx(newName);
  change.old_policy = oldPol;
  change.new_policy = newPol;

  if (isDefault) {
    m_st_default_pp = newPol;
  } else {
    if (mode == CPP_MODIFIED && !change.old_name.empty() && change.old_name != change.name) {
      m_MapPSWDPLC.erase(change.old_name);
    }
    m_MapPSWDPLC[change.name] = newPol;
  }

  RecordChange(change);
  UpdateNames();
  SelectPolicyByName(newName, isDefault);
}

/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_NEW
 */

void CManagePasswordPolicies::OnNewClick( wxCommandEvent& )
{
  if (m_core.IsReadOnly() || m_MapPSWDPLC.size() >= 255)
    return;

  CPasswordPolicy ppdlg(this, m_core, m_MapPSWDPLC);
  PWPolicy st_pp = m_st_default_pp;
  st_pp.usecount = 0;
  ppdlg.SetPolicyData(wxT(""), st_pp, false, false);
  if (ppdlg.ShowModal() == wxID_OK) {
    wxString policyname;

    ppdlg.GetPolicyData(policyname, st_pp);
    st_pp.usecount = 0;
    ApplyPolicyEdit(wxT(""), policyname, PWPolicy(), st_pp, false, CPP_ADD);
  }
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_EDIT
 */

void CManagePasswordPolicies::OnEditPpClick( wxCommandEvent& )
{
  const int row = GetSelectedRow();
  if (row < 0 || m_PolicyNames == NULL || row >= m_PolicyNames->GetNumberRows())
    return;

  const bool isDefault = (row == 0);
  const wxString oldName = m_PolicyNames->GetCellValue(row, 0);
  PWPolicy oldPol;

  if (isDefault) {
    oldPol = m_st_default_pp;
  } else {
    PSWDPolicyMapCIter mapIter = m_MapPSWDPLC.find(tostringx(oldName));
    if (mapIter == m_MapPSWDPLC.end()) {
      ASSERT(0);
      return;
    }
    oldPol = mapIter->second;
  }

  CPasswordPolicy ppdlg(this, m_core, m_MapPSWDPLC);
  ppdlg.SetPolicyData(oldName, oldPol, isDefault, !isDefault && oldPol.usecount > 0);
  if (ppdlg.ShowModal() == wxID_OK && !m_core.IsReadOnly()) {
    wxString newName;
    PWPolicy newPol;
    ppdlg.GetPolicyData(newName, newPol);
    if (isDefault)
      newName = _("Default Policy");
    newPol.usecount = oldPol.usecount;

    if (newName != oldName || newPol != oldPol) {
      ApplyPolicyEdit(oldName, newName, oldPol, newPol, isDefault, CPP_MODIFIED);
    }
  }
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_DELETE
 */

void CManagePasswordPolicies::OnDeleteClick( wxCommandEvent& )
{
  if (m_core.IsReadOnly() || m_PolicyNames == NULL)
    return;

  const int row = GetSelectedRow();
  if (row <= 0 || row >= m_PolicyNames->GetNumberRows())
    return;

  const wxString policyname = m_PolicyNames->GetCellValue(row, 0);
  const StringX sxPolName = tostringx(policyname);
  PSWDPolicyMapIter iter = m_MapPSWDPLC.find(sxPolName);
  if (iter == m_MapPSWDPLC.end() || iter->second.usecount != 0)
    return;

  PolicyChange change;
  change.flags = CPP_DELETE;
  change.is_default = false;
  change.old_name = sxPolName;
  change.name = sxPolName;
  change.old_policy = iter->second;

  m_MapPSWDPLC.erase(iter);
  RecordChange(change);

  UpdateNames();
  SelectPolicyRow(row);
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_LIST
 */

void CManagePasswordPolicies::OnListClick( wxCommandEvent&  )
{
  if (m_bViewPolicy)
    ShowPolicyEntries();
  else
    ShowPolicyDetails();
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_UNDO
 */

void CManagePasswordPolicies::OnUndoClick( wxCommandEvent& )
{
  if (m_core.IsReadOnly() || m_iundo_pos < 0 ||
      m_iundo_pos >= static_cast<int>(m_vchanges.size()))
    return;

  const PolicyChange &change = m_vchanges[static_cast<size_t>(m_iundo_pos)];
  wxString targetName;
  bool selectDefault = change.is_default;

  switch (change.flags) {
  case CPP_ADD:
    m_MapPSWDPLC.erase(change.name);
    selectDefault = true;
    break;
  case CPP_DELETE:
    m_MapPSWDPLC[change.name] = change.old_policy;
    targetName = towxstring(change.name);
    break;
  case CPP_MODIFIED:
    if (change.is_default) {
      m_st_default_pp = change.old_policy;
    } else {
      if (!change.old_name.empty() && change.old_name != change.name)
        m_MapPSWDPLC.erase(change.name);
      const StringX &restoredName =
          change.old_name.empty() ? change.name : change.old_name;
      m_MapPSWDPLC[restoredName] = change.old_policy;
      targetName = towxstring(restoredName);
    }
    break;
  default:
    ASSERT(0);
    return;
  }

  m_iundo_pos--;
  UpdateNames();
  SelectPolicyByName(targetName, selectDefault);
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_REDO
 */

void CManagePasswordPolicies::OnRedoClick( wxCommandEvent& )
{
  if (m_core.IsReadOnly() ||
      m_iundo_pos >= static_cast<int>(m_vchanges.size()) - 1)
    return;

  m_iundo_pos++;
  const PolicyChange &change = m_vchanges[static_cast<size_t>(m_iundo_pos)];
  wxString targetName;
  bool selectDefault = change.is_default;

  switch (change.flags) {
  case CPP_ADD:
    m_MapPSWDPLC[change.name] = change.new_policy;
    targetName = towxstring(change.name);
    break;
  case CPP_DELETE:
    m_MapPSWDPLC.erase(change.name);
    selectDefault = true;
    break;
  case CPP_MODIFIED:
    if (change.is_default) {
      m_st_default_pp = change.new_policy;
    } else {
      if (!change.old_name.empty() && change.old_name != change.name)
        m_MapPSWDPLC.erase(change.old_name);
      m_MapPSWDPLC[change.name] = change.new_policy;
      targetName = towxstring(change.name);
    }
    break;
  default:
    ASSERT(0);
    return;
  }

  UpdateNames();
  SelectPolicyByName(targetName, selectDefault);
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_OK
 */

void CManagePasswordPolicies::OnOkClick( wxCommandEvent& )
{
  /*
   * User may have changed default policy, named policy, none or both.
   * If anything has changed, we treat the change as atomic, creating a multicommand
   * s.t. Undo/Redo will work as expected.
   */
  if (!m_core.IsReadOnly()) {
    PWPolicy olddefpol(PWSprefs::GetInstance()->GetDefaultPolicy());
    bool defChanged = (olddefpol != m_st_default_pp);
    bool namedChanged = (m_MapPSWDPLC != m_core.GetPasswordPolicies());

    if (defChanged || namedChanged) {
      MultiCommands *pmulticmds = MultiCommands::Create(&m_core);
      bool hasCommands = false;

      if (defChanged) {
        // User has changed database default policy - need to update preferences
        // Update the copy only!
        PWSprefs::GetInstance()->SetupCopyPrefs();
        PWSprefs::GetInstance()->SetDefaultPolicy(m_st_default_pp, true);

        // Now get new DB preferences String value
        StringX sxNewDBPrefsString(PWSprefs::GetInstance()->Store(true));

        // Set up Command to update string in database
        if (m_core.GetReadFileVersion() == PWSfile::VCURRENT) {
          pmulticmds->Add(DBPrefsCommand::Create(&m_core, sxNewDBPrefsString));
          hasCommands = true;
        }
      } // defChanged

      if (namedChanged) {
        pmulticmds->Add(DBPolicyNamesCommand::Create(&m_core, m_MapPSWDPLC,
                                                     DBPolicyNamesCommand::NP_REPLACEALL));
        hasCommands = true;
      }
      if (hasCommands)
        m_core.Execute(pmulticmds);
      else
        delete pmulticmds;
    } // defChanged || namedChanged
  }
  EndModal(wxID_OK);
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_CANCEL
 */

void CManagePasswordPolicies::OnCancelClick( wxCommandEvent& event )
{
////@begin wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_CANCEL in CManagePasswordPolicies.
  // Before editing this code, remove the block markers.
  event.Skip();
////@end wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_CANCEL in CManagePasswordPolicies.
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_HELP
 */

void CManagePasswordPolicies::OnHelpClick( wxCommandEvent& event )
{
////@begin wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_HELP in CManagePasswordPolicies.
  // Before editing this code, remove the block markers.
  event.Skip();
////@end wxEVT_COMMAND_BUTTON_CLICKED event handler for wxID_HELP in CManagePasswordPolicies.
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_GENERATE_PASSWORD
 */

void CManagePasswordPolicies::OnGeneratePasswordClick( wxCommandEvent& event )
{
  UNREFERENCED_PARAMETER(event);
  if (m_passwordCtrl == NULL)
    return;

  PWPolicy st_pp = GetSelectedPolicy();
  StringX passwd = st_pp.MakeRandomPassword();
  if (passwd.empty()) {
    wxMessageBox(_("Couldn't generate password - invalid policy"),
                 _("Error"), wxOK | wxICON_ERROR, this);
    return;
  }
  m_passwordCtrl->SetValue(passwd.c_str());
}


/*!
 * wxEVT_COMMAND_BUTTON_CLICKED event handler for ID_BITMAPBUTTON
 */

void CManagePasswordPolicies::OnCopyPasswordClick( wxCommandEvent& )
{
  if (m_passwordCtrl == NULL)
    return;
  const wxString pwd = m_passwordCtrl->GetValue();
  if (!pwd.IsEmpty())
    PWSclipboard::GetInstance()->SetData(tostringx(pwd));
}


/*!
 * wxEVT_GRID_SELECT_CELL event handler for ID_POLICYLIST
 */

void CManagePasswordPolicies::OnSelectCell( wxGridEvent& evt )
{
  evt.Skip();
  if (evt.GetEventObject() == m_PolicyNames &&
      m_PolicyNames != NULL && m_PolicyDetails != NULL && m_PolicyEntries != NULL) {
    const int row = evt.GetRow();
    if (row >= 0 && row < m_PolicyNames->GetNumberRows()) {
      m_curPolRow = row;
      UpdateSelectionUI();
    }
  }
}

