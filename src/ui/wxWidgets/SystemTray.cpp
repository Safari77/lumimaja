/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file SystemTray.cpp
 *
 */
#include <wx/wxprec.h>

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "./passwordsafeframe.h"
#include "./IconProvider.h"
#include "./SystemTray.h"
#include "../../core/PWSprefs.h"
#include "./wxutils.h"
#include "./SystemTrayMenuId.h"

#include <wx/menu.h>

#ifdef __WXMSW__
#include <wx/msw/msvcrt.h>
#endif

BEGIN_EVENT_TABLE( SystemTray, wxTaskBarIcon )
  EVT_MENU( ID_SYSTRAY_RESTORE, SystemTray::OnSysTrayMenuItem )
  EVT_MENU( ID_SYSTRAY_LOCK,    SystemTray::OnSysTrayMenuItem )
  EVT_MENU( ID_SYSTRAY_UNLOCK,  SystemTray::OnSysTrayMenuItem )
  EVT_MENU( wxID_EXIT,          SystemTray::OnSysTrayMenuItem )
  EVT_MENU( wxID_ICONIZE_FRAME, SystemTray::OnSysTrayMenuItem )
  EVT_MENU( ID_CLEARCLIPBOARD,  SystemTray::OnSysTrayMenuItem )
  EVT_MENU( wxID_ABOUT,         SystemTray::OnSysTrayMenuItem )
  EVT_MENU( wxID_CLOSE,         SystemTray::OnSysTrayMenuItem )
  EVT_MENU( ID_SYSTRAY_CLEAR_RUE,  SystemTray::OnSysTrayMenuItem )
  EVT_MENU_RANGE(MIN_RUE_COMMAND_ID, MAX_RUE_COMMAND_ID, SystemTray::OnSysTrayMenuItem )
  EVT_MENU_RANGE(MIN_PIN_COMMAND_ID, MAX_PIN_COMMAND_ID, SystemTray::OnSysTrayMenuItem )
  EVT_TASKBAR_LEFT_DCLICK( SystemTray::OnTaskBarLeftDoubleClick )
END_EVENT_TABLE()

SystemTray::SystemTray(PasswordSafeFrame* frame) : m_frame(frame),
                                                   m_status(TRAY_CLOSED)
{
  RefreshIcons();
}

void SystemTray::RefreshIcons()
{
  iconClosedBlack = IconProvider::GetIcon(IconProvider::IconId::TrayClosedBlack, IconProvider::kTrayIconPx);
  iconClosedBlue = IconProvider::GetIcon(IconProvider::IconId::TrayClosedBlue, IconProvider::kTrayIconPx);
  iconClosedYellow = IconProvider::GetIcon(IconProvider::IconId::TrayClosedYellow, IconProvider::kTrayIconPx);
  iconClosedWhite = IconProvider::GetIcon(IconProvider::IconId::TrayClosedWhite, IconProvider::kTrayIconPx);
  iconUnlocked = IconProvider::GetIcon(IconProvider::IconId::TrayUnlocked, IconProvider::kTrayIconPx);
  iconLocked = IconProvider::GetIcon(IconProvider::IconId::TrayLocked, IconProvider::kTrayIconPx);

  if (IsIconInstalled()) {
    SetTrayStatus(m_status);
  }
}

void SystemTray::SetTrayStatus(TrayStatus status)
{
  m_status = status;

#if wxCHECK_VERSION(2,9,0)
  if (!wxTaskBarIcon::IsAvailable())
    return;
#endif

  if (PWSprefs::GetInstance()->GetPref(PWSprefs::UseSystemTray)) {
     switch(status) {
       case TRAY_CLOSED:
         int closedIconColour;
         closedIconColour = PWSprefs::GetInstance()->GetPref(PWSprefs::ClosedTrayIconColour);
         switch (closedIconColour) { 
           case PWSprefs::stiWhite:
             SetIcon(iconClosedWhite, wxTheApp->GetAppName());
             break;

           case PWSprefs::stiYellow:
             SetIcon(iconClosedYellow, wxTheApp->GetAppName());
             break;

           case PWSprefs::stiBlue:
             SetIcon(iconClosedBlue, wxTheApp->GetAppName());
             break;

           case PWSprefs::stiBlack:
           default:
             SetIcon(iconClosedBlack, wxTheApp->GetAppName());
             break;
         }
         break;

       case TRAY_UNLOCKED:
         SetIcon(iconUnlocked, m_frame->GetCurrentSafe());
         break;

       case TRAY_LOCKED:
         SetIcon(iconLocked, m_frame->GetCurrentSafe());
         break;

       default:
         break;
     }
  }
}

//virtual
wxMenu* SystemTray::CreatePopupMenu()
{
  wxMenu* menu = new wxMenu;

  switch (m_status) {
    case TRAY_UNLOCKED:
      menu->Append(ID_SYSTRAY_LOCK, _("&Lock Safe"))
          ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::Lock, IconProvider::kMenuIconPx));
      break;

    case TRAY_LOCKED:
      menu->Append(ID_SYSTRAY_UNLOCK, _("&Unlock Safe"))
          ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::Unlock, IconProvider::kMenuIconPx));
      break;

    case TRAY_CLOSED:
      menu->Append(wxID_NONE, _("No Safe Open"));
      break;

    default:
      break;
  }

  if (m_status != TRAY_CLOSED) {
    menu->AppendSeparator();
    menu->Append(wxID_CLOSE, _("&Close"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::FileClose, IconProvider::kMenuIconPx));
    if (m_status == TRAY_UNLOCKED) {
      wxMenu *pinnedMenu = GetPinnedEntriesMenu();
      if (pinnedMenu != nullptr) {
        wxMenuItem *pinnedItem = menu->AppendSubMenu(pinnedMenu, _("&Pinned Entries"));
        pinnedItem->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::Pin, IconProvider::kMenuIconPx));
      }
    } else {
      m_pinnedUUIDs.clear();
    }
    menu->AppendSubMenu(GetRecentHistory(), _("&Recent Entries History"));
  } else {
    m_pinnedUUIDs.clear();
  }

  menu->AppendSeparator();
  menu->Append(wxID_ICONIZE_FRAME, _("&Minimize"));
  menu->Append(ID_SYSTRAY_RESTORE, _("&Restore"));
  menu->AppendSeparator();
  menu->Append(ID_CLEARCLIPBOARD, _("&Clear Clipboard"))
      ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::ClearClipboard, IconProvider::kMenuIconPx));
  menu->Append(wxID_ABOUT, _("&About Lumimaja..."))
      ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::About, IconProvider::kMenuIconPx));
  menu->AppendSeparator();
  menu->Append(wxID_EXIT, _("&Exit"))
      ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::Exit, IconProvider::kMenuIconPx));

  //let the user iconize even if its already iconized
  if (!m_frame->IsShown())
    menu->Enable(wxID_ICONIZE_FRAME, false);

  return menu;
}

wxMenu* SystemTray::GetPinnedEntriesMenu()
{
  m_pinnedUUIDs.clear();
  m_frame->GetPinnedEntryUUIDs(m_pinnedUUIDs);
  if (m_pinnedUUIDs.empty()) {
    return nullptr;
  }

  wxMenu* menu = new wxMenu;
  const size_t limit = std::min<size_t>(m_pinnedUUIDs.size(), 256);
  for (size_t idx = 0; idx < limit; ++idx) {
    const CItemData* pci = m_frame->FindEntryByUUID(m_pinnedUUIDs[idx]);
    if (pci == nullptr) {
      continue;
    }
    wxString label = towxstring(pci->GetTitle());
    if (!pci->IsNote() && !pci->IsUserEmpty()) {
      label << wxT(" [") << towxstring(pci->GetUser()) << wxT("]");
    }
    menu->AppendSubMenu(SetupPinnedEntryMenu(pci, idx), label);
  }
  return menu;
}

wxMenu* SystemTray::SetupPinnedEntryMenu(const CItemData* pci, size_t idx)
{
  wxASSERT(pci);

  wxMenu* menu = new wxMenu;

  if (!pci->IsNote()) {
    if (m_frame->HasEffectiveTotp(*pci)) {
      menu->Append(MakePinCommandId(PIN_COPYTOTP, idx), _("Copy &TOTP Auth Code"));
    }
    menu->Append(MakePinCommandId(PIN_COPYPASSWORD, idx), _("&Copy Password to clipboard"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyPassword, IconProvider::kMenuIconPx));
    if (!pci->IsUserEmpty()) {
      menu->Append(MakePinCommandId(PIN_COPYUSERNAME, idx), _("Copy &Username to clipboard"))
          ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyUser, IconProvider::kMenuIconPx));
    }
    if (!pci->IsNotesEmpty()) {
      menu->Append(MakePinCommandId(PIN_COPYNOTES, idx), _("Copy &Notes to clipboard"))
          ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyNotes, IconProvider::kMenuIconPx));
    }
    menu->Append(MakePinCommandId(PIN_AUTOTYPE, idx), _("Perform Auto&Type"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::Autotype, IconProvider::kMenuIconPx));
    menu->AppendSeparator();
    menu->Append(MakePinCommandId(PIN_OPEN, idx), _("&Open Entry..."))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::EntryEdit, IconProvider::kMenuIconPx));
  } else {
    if (!pci->IsNotesEmpty()) {
      menu->Append(MakePinCommandId(PIN_COPYNOTES, idx), _("Copy &Notes to clipboard"))
          ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyNotes, IconProvider::kMenuIconPx));
    }
    menu->Append(MakePinCommandId(PIN_OPEN, idx), _("&Open Note..."))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::EntryEdit, IconProvider::kMenuIconPx));
  }

  menu->Append(MakePinCommandId(PIN_UNPIN, idx), _("Un&pin"));
  return menu;
}

wxMenu* SystemTray::GetRecentHistory()
{
  //Must be on the heap.  wxWidgets will delete it
  wxMenu* menu = new wxMenu;

  menu->Append(ID_SYSTRAY_CLEAR_RUE, _("&Clear Recent History"));
  menu->Append(ID_TRAYRECENT_ENTRY_HELP1, _("Note: Entry format is »Group»Title»Username»"));
  menu->Append(ID_TRAYRECENT_ENTRY_HELP2, _("Note: Empty fields are shown as »*»"));
  menu->AppendSeparator();

  menu->Enable(ID_TRAYRECENT_ENTRY_HELP1, false);
  menu->Enable(ID_TRAYRECENT_ENTRY_HELP2, false);

  std::vector<RUEntryData> menulist;
  m_frame->GetAllMenuItemStrings(menulist);

  for (size_t idx = 0; idx < menulist.size(); ++idx) {
    if (menulist[idx].pci && !menulist[idx].string.empty()) {
      menu->AppendSubMenu(SetupRecentEntryMenu(menulist[idx].pci, idx), towxstring(menulist[idx].string));
    }
  }

  return menu;
}

wxMenu* SystemTray::SetupRecentEntryMenu(const CItemData* pci, size_t idx)
{
  wxASSERT(pci);

  wxMenu* menu = new wxMenu;

  menu->Append(MakeCommandId(RUE_COPYPASSWORD, idx), _("&Copy Password to clipboard"))
      ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyPassword, IconProvider::kMenuIconPx));

  if (!pci->IsUserEmpty())
    menu->Append(MakeCommandId(RUE_COPYUSERNAME, idx), _("Copy &Username to clipboard"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyUser, IconProvider::kMenuIconPx));

  if (!pci->IsNotesEmpty())
    menu->Append(MakeCommandId(RUE_COPYNOTES, idx), _("Copy &Notes to clipboard"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::CopyNotes, IconProvider::kMenuIconPx));

  menu->Append(MakeCommandId(RUE_AUTOTYPE, idx), _("Perform Auto&Type"))
      ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::Autotype, IconProvider::kMenuIconPx));

  if (!pci->IsURLEmpty() && !pci->IsURLEmail())
    menu->Append(MakeCommandId(RUE_COPYURL, idx), _("Copy URL to clipboard"));

  if (!pci->IsEmailEmpty() || (!pci->IsURLEmpty() && pci->IsURLEmail()))
    menu->Append(MakeCommandId(RUE_COPYEMAIL, idx), _("Copy email to clipboard"));

  if (!pci->IsURLEmpty() && !pci->IsURLEmail()) {
    menu->Append(MakeCommandId(RUE_BROWSE, idx), _("&Browse to URL"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::BrowseUrl, IconProvider::kMenuIconPx));
    menu->Append(MakeCommandId(RUE_BROWSEAUTOTYPE, idx), _("Browse to URL + &Autotype"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::BrowseUrlPlus, IconProvider::kMenuIconPx));
  }

  if (!pci->IsEmailEmpty() || (!pci->IsURLEmpty() && pci->IsURLEmail()))
    menu->Append(MakeCommandId(RUE_SENDEMAIL, idx), _("&Send email"))
        ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::SendEmail, IconProvider::kMenuIconPx));

  if (!pci->IsRunCommandEmpty())
    menu->Append(MakeCommandId(RUE_RUNCOMMAND, idx), _("&Run Command"));

  menu->Append(MakeCommandId(RUE_DELETERUEENTRY, idx), _("&Delete from Recent Entry List"))
      ->SetBitmap(IconProvider::GetIcon(IconProvider::IconId::EntryDelete, IconProvider::kMenuIconPx));

  return menu;
}

void SystemTray::OnSysTrayMenuItem(wxCommandEvent& evt)
{
  EventHandlerDisabler ehd(this);

  const int id = evt.GetId();
  if (IsPinTrayCommand(id)) {
    const size_t idx = GetPinTrayIndex(id);
    if (idx < m_pinnedUUIDs.size()) {
      m_frame->ExecutePinnedTrayAction(m_pinnedUUIDs[idx], GetPinTrayOperation(id));
    }
  } else if (IsRUECommand(id)) {
    RUEOperation opn = GetRUEOperation(id);
    if (opn == RUE_DELETERUEENTRY) {
      m_frame->DeleteRUEntry(GetRUEIndex(id));
    }
    else {
      wxCommandEvent cmd(evt.GetEventType(), GetFrameCommandId(opn));
      cmd.SetExtraLong(id);
#if wxCHECK_VERSION(2,9,0)
      m_frame->GetEventHandler()->ProcessEvent(cmd);
#else
      m_frame->ProcessEvent(cmd);
#endif
    }
  }
  else {
    switch(id) {

      case ID_SYSTRAY_RESTORE:
        m_frame->UnlockSafe(true, false); // true => restore UI
        break;

      case ID_SYSTRAY_LOCK:
        m_frame->HideUI(true);
        break;

      case ID_SYSTRAY_UNLOCK:
        m_frame->UnlockSafe(false, false); // false => don't restore UI
        break;

      case ID_SYSTRAY_CLEAR_RUE:
        m_frame->ClearRUEList();
        break;

      case wxID_EXIT:
      case ID_CLEARCLIPBOARD:
      case wxID_ABOUT:
      case wxID_CLOSE:
        m_frame->GetEventHandler()->ProcessEvent(evt);
        break;

      case wxID_ICONIZE_FRAME:
        m_frame->Iconize();
        break;

      default:
        break;
    }
  }
}

void SystemTray::OnTaskBarLeftDoubleClick(wxTaskBarIconEvent& /*evt*/)
{
  EventHandlerDisabler ehd(this);
  m_frame->UnlockSafe(true, false); //true => restore UI
}
