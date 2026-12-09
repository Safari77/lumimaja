/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef LUMIMAJA_THEMEMANAGER_H
#define LUMIMAJA_THEMEMANAGER_H

#include <wx/colour.h>

class wxWindow;

namespace ThemeManager {

/**
 * Initializes system appearance detection (GTK3 settings + XDG Desktop Portal
 * color-scheme listener on Linux) and applies the configured AppearanceMode.
 * Must be called after PWSprefs is available and before top-level windows open.
 */
void Initialize();

/**
 * Unsubscribes from desktop appearance change notifications and releases
 * platform handles. Safe to call multiple times.
 */
void Shutdown();

/**
 * Applies the AppearanceMode currently stored in PWSprefs.
 */
void ApplyFromPrefs();

/**
 * Applies a specific PWSprefs::AppearanceMode value (AppearanceSystem,
 * AppearanceLight, or AppearanceDark) immediately to all open windows.
 */
void ApplyMode(int mode);

/**
 * Refreshes theme-sensitive child widgets (such as wxGrid / wxTreeCtrl)
 * within the given window subtree after a palette or appearance change.
 */
void RefreshWindowTree(wxWindow *root);

/**
 * Returns true if the active UI appearance is dark.
 */
bool IsDarkMode();

/**
 * Theme-aware semantic colors with good contrast in both light and dark modes.
 */
wxColour GetErrorTextColour();
wxColour GetWarningTextColour();
wxColour GetComparisonBackgroundColour();
wxColour GetSubtlePanelBackgroundColour();

} // namespace ThemeManager

#endif // LUMIMAJA_THEMEMANAGER_H
