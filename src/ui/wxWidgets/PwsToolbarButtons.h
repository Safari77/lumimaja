/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef __PWS_TOOLBAR_BUTTONS_H
#define __PWS_TOOLBAR_BUTTONS_H

#include "IconProvider.h"

enum { ID_SEPARATOR = -1 };

struct _PwsToolbarInfo {
  const wxString tooltip;
  int id;
  IconProvider::IconId icon;
};

static const _PwsToolbarInfo PwsToolbarButtons[] = {
    {_("Make New Database"),            wxID_NEW,          IconProvider::IconId::FileNew},
    {_("Open Another Database"),        wxID_OPEN,         IconProvider::IconId::FileOpen},
    {_("Close Database"),               wxID_CLOSE,        IconProvider::IconId::FileClose},
    {_("Save Database"),                wxID_SAVE,         IconProvider::IconId::FileSave},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Copy Password to Clipboard"),   ID_COPYPASSWORD,   IconProvider::IconId::CopyPassword},
    {_("Copy Username to Clipboard"),   ID_COPYUSERNAME,   IconProvider::IconId::CopyUser},
    {_("Copy Notes to Clipboard"),      ID_COPYNOTESFLD,   IconProvider::IconId::CopyNotes},
    {_("Clear the clipboard contents"), ID_CLEARCLIPBOARD, IconProvider::IconId::ClearClipboard},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Perform Autotype"),             ID_AUTOTYPE,       IconProvider::IconId::Autotype},
    {_("Browse to URL"),                ID_BROWSEURL,      IconProvider::IconId::BrowseUrl},
    {_("Send Email"),                   ID_SENDEMAIL,      IconProvider::IconId::SendEmail},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Add New Entry"),                wxID_ADD,          IconProvider::IconId::EntryAdd},
    {_("Add New Note"),                 ID_ADDNOTE,        IconProvider::IconId::NoteAdd},
    {_("Edit an Entry"),                ID_EDIT,           IconProvider::IconId::EntryEdit},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Delete an Entry"),              wxID_DELETE,       IconProvider::IconId::EntryDelete},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Expand All"),                   ID_EXPANDALL,      IconProvider::IconId::ExpandAll},
    {_("Collapse All"),                 ID_COLLAPSEALL,    IconProvider::IconId::CollapseAll},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Options"),                      wxID_PREFERENCES,  IconProvider::IconId::Options},
    {wxT(""),                           ID_SEPARATOR,      IconProvider::IconId::FileNew},
    {_("Help"),                         wxID_HELP,         IconProvider::IconId::Help},
};

#endif
