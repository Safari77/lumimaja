/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef LUMIMAJA_ICONPROVIDER_H
#define LUMIMAJA_ICONPROVIDER_H

#include <wx/bmpbndl.h>
#include <wx/gdicmn.h>
#include <wx/iconbndl.h>
#include <wx/image.h>

namespace IconProvider {

constexpr int kToolbarIconPx = 22;
constexpr int kFindBarIconPx = 20;
constexpr int kDragBarIconPx = 20;
constexpr int kTreeIconPx = 18;
constexpr int kMenuIconPx = 16;
constexpr int kTrayIconPx = 24;

enum class IconId {
  // Main toolbar & common actions
  FileNew,
  FileOpen,
  FileClose,
  FileSave,
  CopyPassword,
  CopyUser,
  CopyNotes,
  ClearClipboard,
  Autotype,
  BrowseUrl,
  BrowseUrlPlus,
  SendEmail,
  EntryAdd,
  EntryEdit,
  EntryDelete,
  ExpandAll,
  CollapseAll,
  Options,
  Help,

  // Dragbar-specific
  DragGroup,
  DragTitle,

  // Find toolbar
  FindClose,
  FindNext,
  FindCaseSensitive,
  FindAdvanced,
  FindReport,
  FindClear,

  // Tree view items & status
  TreeFolder,
  TreeEntry,
  TreeEntryWarn,
  TreeEntryExpired,
  TreeAlias,
  TreeAliasBase,
  TreeAliasBaseWarn,
  TreeAliasBaseExpired,
  TreeShortcut,
  TreeShortcutBase,
  TreeShortcutBaseWarn,
  TreeShortcutBaseExpired,

  // System tray & tray menu
  Lock,
  Unlock,
  About,
  Exit,
  TrayLocked,
  TrayUnlocked,
  TrayClosedBlack,
  TrayClosedBlue,
  TrayClosedYellow,
  TrayClosedWhite,

  // Dialog controls
  YubiKey,
  VirtualKeyboard,
};

enum class IconTone {
  Normal,
  Disabled,
};

/**
 * Returns the decoded high-resolution application logo image (256x256 RGBA)
 * embedded at build time from install/graphics/lumimaja.png.
 */
const wxImage &GetAppLogoImage();

/**
 * Returns a HiDPI-aware wxBitmapBundle of the application logo that renders
 * at the native display pixel density for the requested logical DIP size.
 */
wxBitmapBundle GetAppLogoBundle(const wxSize &logicalSize);

/**
 * Returns a multi-resolution wxIconBundle (16, 24, 32, 48, 64, 128, 256 px)
 * generated from the embedded application logo for top-level windows,
 * taskbars, and Alt-Tab switchers.
 */
wxIconBundle GetAppIconBundle();

/**
 * Returns a HiDPI-aware vector wxBitmapBundle for the requested UI icon,
 * automatically tinted for the active light/dark theme and enabled/disabled
 * tone.
 */
wxBitmapBundle GetIcon(IconId id, const wxSize &logicalSize,
                       IconTone tone = IconTone::Normal);

/**
 * Convenience overload for square icons sized in logical DIPs.
 */
wxBitmapBundle GetIcon(IconId id, int logicalPx = kToolbarIconPx,
                       IconTone tone = IconTone::Normal);

} // namespace IconProvider

#endif // LUMIMAJA_ICONPROVIDER_H
