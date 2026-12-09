/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef LUMIMAJA_HELPDIALOG_H
#define LUMIMAJA_HELPDIALOG_H

class wxWindow;

namespace HelpDialog {

enum class Section {
  Overview = 0,
  Security,
  Entries,
  Autotype,
  ImportExport,
  Appearance,
  Shortcuts,
  CliAndBuild,
};

/**
 * Displays the built-in, theme-aware Lumimaja Help window positioned on the
 * requested section. When invoked from a modal dialog, runs modally; otherwise
 * reuses a single modeless window.
 */
void Show(wxWindow *parent, Section section = Section::Overview);

} // namespace HelpDialog

#endif // LUMIMAJA_HELPDIALOG_H
