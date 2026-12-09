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

} // namespace IconProvider

#endif // LUMIMAJA_ICONPROVIDER_H
