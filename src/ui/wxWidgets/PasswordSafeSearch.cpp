/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "PasswordSafeSearch.h"
#include "../../core/PwsPlatform.h"
#include "../../core/PWHistory.h"
#include "../../core/Util.h"
#include "passwordsafeframe.h"
#include "wxutils.h"
#include "AdvancedSelectionDlg.h"
#include "IconProvider.h"
#include "./SelectionCriteria.h"

////@begin XPM images
////@end XPM images
#include <wx/statline.h>
#include <wx/valgen.h>
#include <wx/srchctrl.h>

#include <functional>
#include <set>
#include <vector>

#ifdef __WXMSW__
#include <wx/msw/msvcrt.h>
#endif

enum { FIND_MENU_POSITION = 4 } ;

////////////////////////////////////////////////////////////////////////////
// PasswordSafeSerach implementation
IMPLEMENT_CLASS( PasswordSafeSearch, wxEvtHandler )

enum {
  ID_FIND_CLOSE = 10061,
  ID_FIND_EDITBOX,
  ID_FIND_NEXT,
  ID_FIND_IGNORE_CASE,
  ID_FIND_ADVANCED_OPTIONS,
  ID_FIND_CREATE_REPORT,
  ID_FIND_CLEAR,
  ID_FIND_STATUS_AREA
};



PasswordSafeSearch::PasswordSafeSearch(PasswordSafeFrame* parent) : m_toolbar(0),
                                                                    m_parentFrame(parent),
                                                                    m_criteria(new SelectionCriteria),
                                                                    m_modified(false)
{
}

PasswordSafeSearch::~PasswordSafeSearch(void)
{
  delete m_toolbar;
  m_toolbar = 0;
  delete m_criteria;
  m_criteria = 0;
}


void PasswordSafeSearch::OnSearchTextChanged(wxCommandEvent& /*evt*/)
{
  SetModified(true);
  ApplyLiveFilter();
}

void PasswordSafeSearch::OnToggleCaseSensitivity(wxCommandEvent& /*evt*/)
{
  SetModified(true);
  ApplyLiveFilter();
}

void PasswordSafeSearch::ReapplyFilter(void)
{
  if (!m_toolbar || !m_toolbar->IsShown()) {
    return;
  }
  SetModified(true);
  ApplyLiveFilter();
}

void PasswordSafeSearch::Reset(void)
{
  m_searchPointer.Clear();
  SetModified(false);
  if (m_toolbar != nullptr) {
    wxSearchCtrl* txtCtrl = wxDynamicCast(m_toolbar->FindControl(ID_FIND_EDITBOX), wxSearchCtrl);
    if (txtCtrl != nullptr) {
      txtCtrl->ChangeValue(wxEmptyString);
    }
    ClearToolbarStatusArea();
    if (m_toolbar->IsShown()) {
      HideSearchToolbar();
    }
  }
}

void PasswordSafeSearch::EnsureFindMenuItems()
{
  wxMenuBar *menuBar = m_parentFrame->GetMenuBar();
  if (menuBar == nullptr) {
    return;
  }
  // Replace the "Find" menu item under Edit menu by "Find Next" and "Find Previous"
  wxMenu* editMenu = 0;
  wxMenuItem* findItem = menuBar->FindItem(wxID_FIND, &editMenu);
  if (findItem && editMenu) {
    if (!menuBar->FindItem(ID_EDITMENU_FIND_NEXT)) {
      editMenu->Insert(FIND_MENU_POSITION, ID_EDITMENU_FIND_NEXT, _("&Find next...\tF3"), wxT(""), wxITEM_NORMAL);
    }
    if (!menuBar->FindItem(ID_EDITMENU_FIND_PREVIOUS)) {
      editMenu->Insert(FIND_MENU_POSITION+1, ID_EDITMENU_FIND_PREVIOUS, _("&Find previous...\tSHIFT+F3"), wxT(""), wxITEM_NORMAL);
    }
  }
}

void PasswordSafeSearch::ApplyLiveFilter()
{
  if (!m_toolbar) {
    return;
  }
  wxSearchCtrl* txtCtrl = wxDynamicCast(m_toolbar->FindControl(ID_FIND_EDITBOX), wxSearchCtrl);
  if (!txtCtrl) {
    return;
  }

  const wxString searchText = txtCtrl->GetValue();
  wxString trimmedSearch = searchText;
  trimmedSearch.Trim(true).Trim(false);
  if (trimmedSearch.IsEmpty()) {
    m_searchPointer.Clear();
    SetModified(false);
    m_parentFrame->ClearSearchFilter();
    ClearToolbarStatusArea();
    return;
  }

  m_searchPointer.Clear();
  const bool caseSensitive = m_toolbar->GetToolState(ID_FIND_IGNORE_CASE);
  if (!m_toolbar->GetToolState(ID_FIND_ADVANCED_OPTIONS)) {
    FindMatches(tostringx(searchText), caseSensitive, m_searchPointer,
                m_parentFrame->GetEntryIter(), m_parentFrame->GetEntryEndIter(),
                get_second<ItemList>());
  } else {
    FindMatches(tostringx(searchText), caseSensitive, m_searchPointer,
                m_criteria->GetSelectedFields(), m_criteria->HasSubgroupRestriction(),
                m_criteria->SubgroupSearchText(), m_criteria->SubgroupObject(),
                m_criteria->SubgroupFunction(), m_criteria->CaseSensitive(),
                m_parentFrame->GetEntryIter(), m_parentFrame->GetEntryEndIter(),
                get_second<ItemList>());
  }

  const UUIDVector& matchedVec = m_searchPointer.GetUUIDs();
  std::set<pws_os::CUUID> matchedSet(matchedVec.begin(), matchedVec.end());
  m_parentFrame->SetSearchFilter(matchedSet);

  // Order search pointer in visual tree order when Tree view is active
  if (m_parentFrame->IsTreeView() && !matchedSet.empty()) {
    OrderedItemList olist;
    olist.reserve(matchedSet.size());
    m_parentFrame->FlattenTree(olist);
    m_searchPointer.Clear();
    for (const auto& item : olist) {
      uuid_array_t uuid;
      item.GetUUID(uuid);
      m_searchPointer.Add(pws_os::CUUID(uuid));
    }
  }

  m_criteria->Clean();
  SetModified(false);
  m_searchPointer.InitIndex();
  UpdateView();
  EnsureFindMenuItems();
}


/*!
 * wxEVT_COMMAND_TEXT_ENTER event handler for ID_FIND_EDITBOX
 */

void PasswordSafeSearch::OnDoSearch(wxCommandEvent& evt)
{
  if (!m_toolbar) {
    return;
  }
  wxSearchCtrl* txtCtrl = wxDynamicCast(m_toolbar->FindControl(ID_FIND_EDITBOX), wxSearchCtrl);
  if (!txtCtrl) {
    return;
  }

  const wxString searchText = txtCtrl->GetValue();
  if (searchText.IsEmpty()) {
    ApplyLiveFilter();
    return;
  }

  if (m_criteria->IsDirty() || IsModified() || m_searchPointer.IsEmpty()) {
    ApplyLiveFilter();
    if (evt.GetEventType() == wxEVT_COMMAND_TEXT_ENTER && m_searchPointer.Size() == 1) {
      m_parentFrame->FocusActiveView();
    }
    return;
  }

  if (evt.GetEventType() == wxEVT_COMMAND_TEXT_ENTER && m_searchPointer.Size() == 1) {
    m_parentFrame->FocusActiveView();
    return;
  }

  ++m_searchPointer;
  UpdateView();
  EnsureFindMenuItems();
}

void PasswordSafeSearch::UpdateView()
{
  if (m_toolbar == nullptr) {
    return;
  }
  wxStaticText* statusArea = wxDynamicCast(m_toolbar->FindWindow(ID_FIND_STATUS_AREA), wxStaticText);
  wxASSERT(statusArea);

  if (!m_searchPointer.IsEmpty()) {
    m_parentFrame->SelectItem(*m_searchPointer);
  }
  if (statusArea != nullptr) {
    statusArea->SetLabel(m_searchPointer.GetLabel());
  }
}

void PasswordSafeSearch::FindNext()
{
    if (!m_searchPointer.IsEmpty()) {
      ++m_searchPointer;
      UpdateView();
    }
}

void PasswordSafeSearch::FindPrevious()
{
    if (!m_searchPointer.IsEmpty()) {
      --m_searchPointer;
      UpdateView();
    }
}


/*!
 * wxEVT_COMMAND_TOOL_CLICKED event handler for ID_FIND_CLOSE
 */

void PasswordSafeSearch::OnSearchClose(wxCommandEvent& /* evt */)
{
  HideSearchToolbar();
}

void PasswordSafeSearch::OnSearchClear(wxCommandEvent& /* evt */)
{
  wxSearchCtrl* txtCtrl = wxDynamicCast(m_toolbar->FindControl(ID_FIND_EDITBOX), wxSearchCtrl);
  wxCHECK_RET(txtCtrl, wxT("Could not get search ctrl from toolbar"));
  txtCtrl->ChangeValue(wxEmptyString);
  m_searchPointer.Clear();
  SetModified(false);
  m_parentFrame->ClearSearchFilter();
  ClearToolbarStatusArea();
  txtCtrl->SetFocus();
}

void PasswordSafeSearch::HideSearchToolbar()
{
  m_parentFrame->ClearSearchFilter();
  if (m_toolbar != nullptr) {
    m_toolbar->Show(false);
  }
  if (wxSizer *sizer = m_parentFrame->GetSizer(); sizer != nullptr) {
    sizer->Layout();
  }
  m_parentFrame->FocusActiveView();

  wxMenuBar *menuBar = m_parentFrame->GetMenuBar();
  if (menuBar == nullptr) {
    return;
  }
  wxMenu* editMenu = 0; // will be set by FindItem() below
  wxMenuItem* findNextItem = menuBar->FindItem(ID_EDITMENU_FIND_NEXT, &editMenu);
  if (editMenu) { //the menu might not have been modified if nothing was actually searched for
    if (findNextItem)
      editMenu->Delete(findNextItem);

    wxMenuItem* findPreviousItem = menuBar->FindItem(ID_EDITMENU_FIND_PREVIOUS, 0);
    if (findPreviousItem)
      editMenu->Delete(findPreviousItem);
  }
}

void PasswordSafeSearch::ClearToolbarStatusArea()
{
  wxStaticText* statusArea = wxDynamicCast(m_toolbar->FindWindow(ID_FIND_STATUS_AREA), wxStaticText);
  wxCHECK_RET(statusArea, wxT("Could not retrieve status area from search bar"));
  statusArea->SetLabel(wxEmptyString);
}

struct FindDlgType {
  static wxString GetAdvancedSelectionTitle() {
    return _("Advanced Find Options");
  }

  static bool IsMandatoryField(CItemData::FieldType /*field*/) {
    return false;
  }

  static bool IsPreselectedField(CItemData::FieldType /*field*/) {
    return true;
  }

  static bool IsUsableField(CItemData::FieldType field) {
    switch (field) {
      case CItemData::GROUP:
      case CItemData::TITLE:
      case CItemData::USER:
      case CItemData::NOTES:
      case CItemData::PASSWORD:
      case CItemData::URL:
      case CItemData::AUTOTYPE:
      case CItemData::PWHIST:
      case CItemData::RUNCMD:
      case CItemData::EMAIL:
      case CItemData::SYMBOLS:
        return true;
      default:
        return false;
    }
  }

  static bool ShowFieldSelection() {
    return true;
  }

  static wxString GetTaskWord() {
    return _("search");
  }
};

IMPLEMENT_CLASS_TEMPLATE( AdvancedSelectionDlg, wxDialog, FindDlgType )

/*!
 * wxEVT_COMMAND_TOOL_CLICKED event handler for ID_FIND_ADVANCED_OPTIONS
 */
void PasswordSafeSearch::OnAdvancedSearchOptions(wxCommandEvent& evt)
{
  if (evt.IsChecked()) {
    m_criteria->Clean();
    AdvancedSelectionDlg<FindDlgType> dlg(m_parentFrame, m_criteria);
    if (dlg.ShowModal() == wxID_OK) {
      // No check for m_criteria.IsDirty() here because we want to start a new search
      // whether or not the group/field selection were modified because user just
      // toggled the "Advanced Options" on.  It was OFF before just now.
      m_searchPointer.Clear();
      SetModified(true);
      ApplyLiveFilter();
    }
    else {
      // No change, but need to toggle off "Advanced Options" button manually
      m_toolbar->ToggleTool(evt.GetId(), false);
    }
  }
  else {
    // Advanced Options were toggled off.  Start a new search next time
    m_searchPointer.Clear();
    SetModified(true);
    ApplyLiveFilter();
  }
}

void PasswordSafeSearch::RefreshButtons(void)
{
  if (!m_toolbar)
    return;

  struct SearchBarButtonInfo {
    int id;
    IconProvider::IconId icon;
  };
  static constexpr SearchBarButtonInfo kSearchBarButtons[] = {
      {ID_FIND_CLOSE,            IconProvider::IconId::FindClose},
      {ID_FIND_NEXT,             IconProvider::IconId::FindNext},
      {ID_FIND_IGNORE_CASE,      IconProvider::IconId::FindCaseSensitive},
      {ID_FIND_ADVANCED_OPTIONS, IconProvider::IconId::FindAdvanced},
      {ID_FIND_CREATE_REPORT,    IconProvider::IconId::FindReport},
      {ID_FIND_CLEAR,            IconProvider::IconId::FindClear},
  };

  const wxSize iconSize = IconProvider::GetScaledSize(IconProvider::kFindBarIconPx);
  const bool sizeChanged = (m_toolbar->GetToolBitmapSize() != iconSize);
  if (sizeChanged) {
    m_toolbar->SetToolBitmapSize(iconSize);
  }

  for (const auto &btn : kSearchBarButtons) {
    m_toolbar->SetToolNormalBitmap(
        btn.id, IconProvider::GetIcon(btn.icon, IconProvider::kFindBarIconPx));
    m_toolbar->SetToolDisabledBitmap(
        btn.id, IconProvider::GetIcon(btn.icon, IconProvider::kFindBarIconPx,
                                      IconProvider::IconTone::Disabled));
  }
  if (sizeChanged) {
    m_toolbar->Realize();
    m_toolbar->InvalidateBestSize();
    if (wxWindow* parent = m_toolbar->GetParent(); parent != nullptr) {
      parent->Layout();
    }
    if (m_parentFrame != nullptr) {
      m_parentFrame->Layout();
    }
  }
  m_toolbar->Refresh();
}

/**
 * Recreates the search bar with the last state 
 * regarding its visibility on the UI.
 */
void PasswordSafeSearch::ReCreateSearchBar(void)
{
  if (m_toolbar != nullptr) {
    // remember last status of search bar
    bool show = m_toolbar->IsShown();

    // destroy the existing search bar
    wxDELETE(m_toolbar);

    // here a new search bar is going to be created
    // right after creation it appears on the UI
    CreateSearchBar();

    // if the previous searc bar was hidden then
    // hide also the new one
    if (show == false)
      HideSearchToolbar();
  }
}

/*!
 * Creates the search bar and keeps it hidden
 */
void PasswordSafeSearch::CreateSearchBar()
{
  wxASSERT(m_toolbar == 0);
  wxPanel *panel = new wxPanel(m_parentFrame, wxID_ANY);
  wxBoxSizer *panelSizer = new wxBoxSizer(wxVERTICAL);
  panel->SetSizer(panelSizer);
  m_toolbar = new wxToolBar(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxTB_BOTTOM | wxTB_HORIZONTAL,  wxT("SearchBar"));
  m_toolbar->SetToolBitmapSize(IconProvider::GetScaledSize(IconProvider::kFindBarIconPx));
  panelSizer->Add(m_toolbar, wxSizerFlags().Proportion(1).Expand());

  const auto iconNormal = [](IconProvider::IconId id) {
    return IconProvider::GetIcon(id, IconProvider::kFindBarIconPx);
  };
  const auto iconDisabled = [](IconProvider::IconId id) {
    return IconProvider::GetIcon(id, IconProvider::kFindBarIconPx, IconProvider::IconTone::Disabled);
  };

  m_toolbar->AddTool(ID_FIND_CLOSE, wxT(""), iconNormal(IconProvider::IconId::FindClose), iconDisabled(IconProvider::IconId::FindClose), wxITEM_NORMAL, _("Close SearchBar"));
  wxSize srchCtrlSize(m_parentFrame->GetSize().GetWidth()/5, wxDefaultSize.GetHeight());
  wxSearchCtrl* srchCtrl = new wxSearchCtrl(m_toolbar, ID_FIND_EDITBOX, wxEmptyString, wxDefaultPosition, srchCtrlSize, wxTE_PROCESS_ENTER);
  srchCtrl->ShowCancelButton(true);
  srchCtrl->ShowSearchButton(true);

  m_toolbar->AddControl(srchCtrl);
  m_toolbar->AddTool(ID_FIND_NEXT, wxT(""), iconNormal(IconProvider::IconId::FindNext), iconDisabled(IconProvider::IconId::FindNext), wxITEM_NORMAL, _("Find Next"));
  m_toolbar->AddCheckTool(ID_FIND_IGNORE_CASE, wxT(""), iconNormal(IconProvider::IconId::FindCaseSensitive), iconDisabled(IconProvider::IconId::FindCaseSensitive), _("Case Sensitive Search"));
  m_toolbar->AddTool(ID_FIND_ADVANCED_OPTIONS, wxT(""), iconNormal(IconProvider::IconId::FindAdvanced), iconDisabled(IconProvider::IconId::FindAdvanced), wxITEM_CHECK, _("Advanced Find Options"));
  m_toolbar->AddTool(ID_FIND_CREATE_REPORT, wxT(""), iconNormal(IconProvider::IconId::FindReport), iconDisabled(IconProvider::IconId::FindReport), wxITEM_NORMAL, _("Create report of previous Find search"));
  m_toolbar->AddTool(ID_FIND_CLEAR, wxT(""), iconNormal(IconProvider::IconId::FindClear), iconDisabled(IconProvider::IconId::FindClear), wxITEM_NORMAL, _("Clear Find"));
  m_toolbar->AddControl(new wxStaticText(m_toolbar, ID_FIND_STATUS_AREA, wxEmptyString, wxDefaultPosition, srchCtrlSize.Scale(3,1), wxTE_READONLY));

  RefreshButtons();

  if (!m_toolbar->Realize())
    wxMessageBox(_("Could not create Search Bar"), _("Lumimaja"));

  wxSizer* origSizer = m_parentFrame->GetSizer();
  wxASSERT(origSizer);
  if (!origSizer) return;
  wxASSERT(origSizer->IsKindOf(wxBoxSizer(wxVERTICAL).GetClassInfo()));
  wxASSERT(((wxBoxSizer*)origSizer)->GetOrientation() == wxVERTICAL);
  origSizer->Add(panel, 0, wxEXPAND);
  origSizer->Layout();
  if (!m_toolbar->Show(true) && !m_toolbar->IsShownOnScreen())
    wxMessageBox(_("Could not display searchbar"));

  //This gross hack is the only way I could think of to get ESC keystrokes from the text ctrl user is typing into
  if (wxDynamicCast(static_cast<wxControl*>(srchCtrl), wxTextCtrl)) {
    //searchCtrl is a wxTextCtrl derivative, like on Mac OS X 10.3+
    wxDynamicCast(static_cast<wxControl*>(srchCtrl), wxTextCtrl)->Connect(wxEVT_CHAR, wxCharEventHandler(PasswordSafeSearch::OnSearchBarTextChar), NULL, this);
  }
  else {
    //The wxTextCtrl is buried inside the wxSearchCtrl
    wxWindowList& srchChildren = srchCtrl->GetChildren();
    for( wxWindowList::const_iterator itr = srchChildren.begin(); itr != srchChildren.end(); ++itr) {
      wxTextCtrl* txtCtrl = wxDynamicCast(*itr, wxTextCtrl);
      if (txtCtrl) {
        txtCtrl->Connect(wxEVT_CHAR, wxCharEventHandler(PasswordSafeSearch::OnSearchBarTextChar), NULL, this);
        break;
      }
    }
  }
  srchCtrl->Connect(wxEVT_COMMAND_TEXT_UPDATED, wxCommandEventHandler(PasswordSafeSearch::OnSearchTextChanged), NULL, this);
  srchCtrl->Connect(wxEVT_COMMAND_SEARCHCTRL_SEARCH_BTN, wxCommandEventHandler(PasswordSafeSearch::OnDoSearch), NULL, this);
  srchCtrl->Connect(wxEVT_COMMAND_SEARCHCTRL_CANCEL_BTN, wxCommandEventHandler(PasswordSafeSearch::OnSearchClear), NULL, this);
  srchCtrl->Connect(wxEVT_COMMAND_TEXT_ENTER, wxTextEventHandler(PasswordSafeSearch::OnDoSearch), NULL, this);
  m_toolbar->Connect(ID_FIND_CLOSE, wxEVT_COMMAND_TOOL_CLICKED, wxCommandEventHandler(PasswordSafeSearch::OnSearchClose), NULL, this);
  m_toolbar->Connect(ID_FIND_IGNORE_CASE, wxEVT_COMMAND_TOOL_CLICKED, wxCommandEventHandler(PasswordSafeSearch::OnToggleCaseSensitivity), NULL, this);
  m_toolbar->Connect(ID_FIND_ADVANCED_OPTIONS, wxEVT_COMMAND_TOOL_CLICKED, wxCommandEventHandler(PasswordSafeSearch::OnAdvancedSearchOptions), NULL, this);
  m_toolbar->Connect(ID_FIND_NEXT, wxEVT_COMMAND_TOOL_CLICKED, wxCommandEventHandler(PasswordSafeSearch::OnDoSearch), NULL, this);
  m_toolbar->Connect(ID_FIND_CLEAR, wxEVT_COMMAND_TOOL_CLICKED, wxCommandEventHandler(PasswordSafeSearch::OnSearchClear), NULL, this);
}

void PasswordSafeSearch::OnSearchBarTextChar(wxKeyEvent& evt)
{
  const int keyCode = evt.GetKeyCode();
  if (keyCode == WXK_ESCAPE) {
    if (m_toolbar != nullptr) {
      wxSearchCtrl* txtCtrl = wxDynamicCast(m_toolbar->FindControl(ID_FIND_EDITBOX), wxSearchCtrl);
      if (txtCtrl != nullptr) {
        txtCtrl->ChangeValue(wxEmptyString);
      }
    }
    m_searchPointer.Clear();
    SetModified(false);
    ClearToolbarStatusArea();
    HideSearchToolbar();
  } else if (keyCode == WXK_DOWN) {
    if (!m_searchPointer.IsEmpty()) {
      m_parentFrame->FocusActiveView();
    } else {
      evt.Skip();
    }
  } else if (keyCode == WXK_F3) {
    if (evt.ShiftDown()) {
      FindPrevious();
    } else {
      FindNext();
    }
  } else {
    evt.Skip();
  }
}

/*!
 * Called when user clicks Find from Edit menu, or presses Ctrl-F
 */
void PasswordSafeSearch::Activate(void)
{
  if (!m_toolbar)
    CreateSearchBar();
  else {
    if ( m_toolbar->IsShownOnScreen() ) {
      if (wxControl *edit = m_toolbar->FindControl(ID_FIND_EDITBOX); edit != nullptr) {
        edit->SetFocus();
      }
    }
    else if (m_toolbar->Show(true)) {
      wxSize srchCtrlSize(m_parentFrame->GetSize().GetWidth()/5, wxDefaultSize.GetHeight());
      if (wxControl *edit = m_toolbar->FindControl(ID_FIND_EDITBOX); edit != nullptr) {
        edit->SetSize(srchCtrlSize);
      }
      if (wxSizer *sizer = m_parentFrame->GetSizer(); sizer != nullptr) {
        sizer->Layout();
      }
    }
    else {
      const wxPoint pt = m_toolbar->GetPosition();
      const wxSize sz = m_toolbar->GetSize();
      wxMessageBox(wxString() << _("Could not re-display searchbar at ") << pt << _(" of size ") << sz
                              << _(" because ") << (m_toolbar->IsShownOnScreen()? _("it's already visible"): _(" of an error")));
    }
  }

  wxCHECK_RET(m_toolbar, wxT("Could not create or retrieve search bar"));

  wxSearchCtrl* txtCtrl = wxDynamicCast(m_toolbar->FindControl(ID_FIND_EDITBOX), wxSearchCtrl);
  if (txtCtrl != nullptr) {
    txtCtrl->SetFocus();
    txtCtrl->SelectAll();
    if (!txtCtrl->GetValue().IsEmpty()) {
      ApplyLiveFilter();
      return;
    }
  }
  ClearToolbarStatusArea();
}


template <class Iter, class Accessor>
void PasswordSafeSearch::FindMatches(const StringX& searchText, bool fCaseSensitive, SearchPointer& searchPtr, Iter begin, Iter end, Accessor afn)
{
  searchPtr.Clear();
  //As per original Windows code, default search is for all text fields
  CItemData::FieldBits bsFields;
  bsFields.set();

  return FindMatches(searchText, fCaseSensitive, searchPtr, bsFields, false, wxEmptyString, CItemData::END, PWSMatch::MR_INVALID, false, begin, end, afn);
}

bool FindNoCase( const StringX& src, const StringX& dest)
{
    StringX srcLower = src;
    ToLower(srcLower);

    StringX destLower = dest;
    ToLower(destLower);

    return destLower.find(srcLower) != StringX::npos;
}

template <class Iter, class Accessor>
void PasswordSafeSearch::FindMatches(const StringX& searchText, bool fCaseSensitive, SearchPointer& searchPtr,
                                       const CItemData::FieldBits& bsFields, bool fUseSubgroups, const wxString& subgroupText,
                                       CItemData::FieldType subgroupObject, PWSMatch::MatchRule subgroupFunction,
                                       bool subgroupFunctionCaseSensitive, Iter begin, Iter end, Accessor afn)
{
  if (searchText.empty())
      return;

  searchPtr.Clear();

  // Split query on whitespace so multi-term queries match across fields (AND across terms)
  std::vector<StringX> tokens;
  size_t pos = 0;
  while (pos < searchText.size()) {
    while (pos < searchText.size() &&
           (searchText[pos] == L' ' || searchText[pos] == L'\t' ||
            searchText[pos] == L'\r' || searchText[pos] == L'\n')) {
      ++pos;
    }
    const size_t start = pos;
    while (pos < searchText.size() &&
           searchText[pos] != L' ' && searchText[pos] != L'\t' &&
           searchText[pos] != L'\r' && searchText[pos] != L'\n') {
      ++pos;
    }
    if (pos > start) {
      tokens.push_back(searchText.substr(start, pos - start));
    }
  }
  if (tokens.empty()) {
    return;
  }

  typedef StringX (CItemData::*ItemDataFuncT)() const;

  struct {
      CItemData::FieldType type;
      ItemDataFuncT        func;
  } ItemDataFields[] = {  {CItemData::GROUP,     &CItemData::GetGroup},
                          {CItemData::TITLE,     &CItemData::GetTitle},
                          {CItemData::USER,      &CItemData::GetUser},
                          {CItemData::PASSWORD,  &CItemData::GetPassword},
//                        {CItemData::NOTES,     &CItemData::GetNotes},
                          {CItemData::URL,       &CItemData::GetURL},
                          {CItemData::EMAIL,     &CItemData::GetEmail},
                          {CItemData::RUNCMD,    &CItemData::GetRunCommand},
                          {CItemData::AUTOTYPE,  &CItemData::GetAutoType},
                          {CItemData::XTIME_INT, &CItemData::GetXTimeInt},

                      };

  for ( Iter itr = begin; itr != end; ++itr) {

    const int fn = (subgroupFunctionCaseSensitive? -subgroupFunction: subgroupFunction);
    if (fUseSubgroups && !afn(itr).Matches(stringT(subgroupText.c_str()), subgroupObject, fn))
        continue;

    bool allTokensMatched = true;
    for (const auto& token : tokens) {
      bool found = false;
      for (size_t idx = 0; idx < NumberOf(ItemDataFields) && !found; ++idx) {
        if (bsFields.test(ItemDataFields[idx].type)) {
            const StringX str = (afn(itr).*ItemDataFields[idx].func)();
            found = fCaseSensitive? str.find(token) != StringX::npos: FindNoCase(token, str);
        }
      }

      if (!found && bsFields.test(CItemData::NOTES)) {
          StringX str = afn(itr).GetNotes();
          found = fCaseSensitive? str.find(token) != StringX::npos: FindNoCase(token, str);
      }

      if (!found && bsFields.test(CItemData::ATTACHMENTS) && afn(itr).IsAttachmentsSet()) {
          const StringX str = afn(itr).GetAttachmentsSearchText();
          found = fCaseSensitive? str.find(token) != StringX::npos: FindNoCase(token, str);
      }

      if (!found && bsFields.test(CItemData::PWHIST)) {
          size_t pwh_max, err_num;
          PWHistList pwhistlist;
          CreatePWHistoryList(afn(itr).GetPWHistory(), pwh_max, err_num,
                              pwhistlist, PWSUtil::TMC_XML);
          for (PWHistList::iterator iter = pwhistlist.begin(); iter != pwhistlist.end(); iter++) {
            const PWHistEntry &pwshe = *iter;
            found = fCaseSensitive? pwshe.password.find(token) != StringX::npos: FindNoCase(token, pwshe.password );
            if (found)
              break;  // break out of for loop
          }
          pwhistlist.clear();
      }

      if (!found) {
        allTokensMatched = false;
        break;
      }
    }

    if (allTokensMatched) {
        uuid_array_t uuid;
        afn(itr).GetUUID(uuid);
        searchPtr.Add(pws_os::CUUID(uuid));
    }
  }
}

/////////////////////////////////////////////////
// SearchPointer class definition
SearchPointer& SearchPointer::operator++()
{ //prefix operator, to prevent copying itself
  if (!m_indices.empty()) {
    m_currentIndex++;
    if (m_currentIndex == m_indices.end()) {
      m_currentIndex = m_indices.begin();
      PrintLabel(_("Search hit bottom, continuing at top").c_str());
    }
    else {
      PrintLabel();
    }
  }
  else {
    m_currentIndex = m_indices.end();
  }

  return *this;
}

SearchPointer& SearchPointer::operator--()
{ //prefix operator, to prevent copying itself
  if (!m_indices.empty()) {
    if (m_currentIndex == m_indices.begin()) {
      m_currentIndex = --m_indices.end();
      PrintLabel(_("Search hit top, continuing at bottom").c_str());
    }
    else {
      m_currentIndex--;
      PrintLabel();
    }
  }
  else
    m_currentIndex = m_indices.end();

  return *this;
}

void SearchPointer::PrintLabel(const TCHAR* prefix /*= 0*/)
{
  if (m_indices.empty())
    m_label = _("No matches found");
  else if (m_indices.size() == 1)
    m_label = _("1 match");
  else {
    // need a const object so we get both args to distance() as const iterators
    const SearchIndices& idx = m_indices;
    m_label.Clear();
    m_label << std::distance(idx.begin(), m_currentIndex)+1 << '/' << m_indices.size() << wxT(" matches");
    if (prefix)
      m_label = wxString(prefix) + wxT(".  ") + m_label;
  }
}
