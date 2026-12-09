/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file PWSDragBar.cpp
* 
*/
// For compilers that support precompilation, includes "wx/wx.h".
#include <wx/wxprec.h>

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

////@begin includes
#include "IconProvider.h"
#include "PWSDragBar.h"
#include "passwordsafeframe.h"
#include "../../os/pws_tchar.h"
#include "../../core/PwsPlatform.h"
#include "../../core/ItemData.h"
#include "./wxutils.h"
////@end includes

#ifdef __WXMSW__
#include <wx/msw/msvcrt.h>
#endif

////@begin XPM images
////@end XPM images

IMPLEMENT_CLASS( PWSDragBar, CDragBar )

enum { DRAGBAR_TOOLID_BASE = 100 };

struct _DragbarElementInfo {
  const TCHAR* name;
  IconProvider::IconId icon;
  CItemData::FieldType ft;
} DragbarElements[] = {
    {_T("Group"),    IconProvider::IconId::DragGroup,    CItemData::GROUP},
    {_T("Title"),    IconProvider::IconId::DragTitle,    CItemData::TITLE},
    {_T("User"),     IconProvider::IconId::CopyUser,     CItemData::USER},
    {_T("Password"), IconProvider::IconId::CopyPassword, CItemData::PASSWORD},
    {_T("Notes"),    IconProvider::IconId::CopyNotes,    CItemData::NOTES},
    {_T("URL"),      IconProvider::IconId::BrowseUrl,    CItemData::URL},
    {_T("Email"),    IconProvider::IconId::SendEmail,    CItemData::EMAIL},
};

PWSDragBar::PWSDragBar(PasswordSafeFrame* frame) : CDragBar(frame, this), m_frame(frame)
{
  RefreshButtons();
}

void PWSDragBar::RefreshButtons()
{
  if (GetToolsCount() == 0) {
    for (int idx = 0; size_t(idx) < NumberOf(DragbarElements); ++idx) {
      AddTool(idx + DRAGBAR_TOOLID_BASE,
              IconProvider::GetIcon(DragbarElements[idx].icon, IconProvider::kDragBarIconPx),
              wxString(_("Drag this image onto another window to paste the '"))
                  << DragbarElements[idx].name << _("' field."),
              IconProvider::GetIcon(DragbarElements[idx].icon, IconProvider::kDragBarIconPx,
                                    IconProvider::IconTone::Disabled));
    }
  } else {
    for (int idx = 0; size_t(idx) < NumberOf(DragbarElements); ++idx) {
      SetToolBitmaps(
          idx + DRAGBAR_TOOLID_BASE,
          IconProvider::GetIcon(DragbarElements[idx].icon, IconProvider::kDragBarIconPx),
          IconProvider::GetIcon(DragbarElements[idx].icon, IconProvider::kDragBarIconPx,
                                IconProvider::IconTone::Disabled));
    }
  }
}

PWSDragBar::~PWSDragBar()
{
}

wxString PWSDragBar::GetText(int id) const
{
  const int idx = id - DRAGBAR_TOOLID_BASE;
  wxASSERT(idx >= 0 && size_t(idx) < NumberOf(DragbarElements));
  if (idx < 0 || size_t(idx) >= NumberOf(DragbarElements)) {
    return wxEmptyString;
  }

  CItemData* item = m_frame->GetSelectedEntry();
  if (item) {
    return towxstring(item->GetFieldValue(DragbarElements[idx].ft));
  }
  return wxEmptyString;
}

bool PWSDragBar::IsEnabled(int id) const
{
  const int idx = id - DRAGBAR_TOOLID_BASE;
  wxASSERT( idx >= 0 && size_t(idx) < NumberOf(DragbarElements));
  if (idx < 0 || size_t(idx) >= NumberOf(DragbarElements)) {
    return false;
  }

  CItemData* item = m_frame->GetSelectedEntry();
  return item != 0 && item->GetFieldValue(DragbarElements[idx].ft).empty() == false;
}
