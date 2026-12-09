/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "IconProvider.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <wx/bitmap.h>
#include <wx/icon.h>
#include <wx/mstream.h>

namespace {

#include "lumimaja_logo_png.inc"

class ScaledImageBundleImpl final : public wxBitmapBundleImpl {
public:
  ScaledImageBundleImpl(const wxImage &source, const wxSize &defaultSize)
      : m_source(source), m_defaultSize(defaultSize) {}

  wxSize GetDefaultSize() const override { return m_defaultSize; }

  wxSize GetPreferredBitmapSizeAtScale(double scale) const override {
    const double safeScale = (scale > 0.0) ? scale : 1.0;
    const int width = std::max(1, static_cast<int>(std::lround(m_defaultSize.x * safeScale)));
    const int height = std::max(1, static_cast<int>(std::lround(m_defaultSize.y * safeScale)));
    return wxSize(width, height);
  }

  wxBitmap GetBitmap(const wxSize &size) override {
    if (!m_source.IsOk() || size.x <= 0 || size.y <= 0) {
      return wxNullBitmap;
    }
    if (m_cachedBitmap.IsOk() && m_cachedSize == size) {
      return m_cachedBitmap;
    }

    if (size.x == m_source.GetWidth() && size.y == m_source.GetHeight()) {
      m_cachedBitmap = wxBitmap(m_source);
    } else {
      m_cachedBitmap = wxBitmap(m_source.Scale(size.x, size.y, wxIMAGE_QUALITY_HIGH));
    }
    m_cachedSize = size;
    return m_cachedBitmap;
  }

private:
  wxImage m_source;
  wxSize m_defaultSize;
  wxSize m_cachedSize;
  wxBitmap m_cachedBitmap;
};

} // namespace

namespace IconProvider {

const wxImage &GetAppLogoImage() {
  static wxImage s_logoImage;
  if (!s_logoImage.IsOk()) {
    if (wxImage::FindHandler(wxBITMAP_TYPE_PNG) == nullptr) {
#if wxUSE_LIBPNG
      wxImage::AddHandler(new wxPNGHandler);
#endif
    }
    wxMemoryInputStream stream(kLumimajaLogoPng.data(), kLumimajaLogoPng.size());
    wxImage decoded;
    if (decoded.LoadFile(stream, wxBITMAP_TYPE_PNG) && decoded.IsOk()) {
      s_logoImage = decoded;
    }
  }
  return s_logoImage;
}

wxBitmapBundle GetAppLogoBundle(const wxSize &logicalSize) {
  const wxImage &logo = GetAppLogoImage();
  if (!logo.IsOk() || logicalSize.x <= 0 || logicalSize.y <= 0) {
    return wxBitmapBundle();
  }
  // wxBitmapBundle::FromImpl takes ownership of the ref-counted impl pointer.
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
  return wxBitmapBundle::FromImpl(new ScaledImageBundleImpl(logo, logicalSize));
}

wxIconBundle GetAppIconBundle() {
  wxIconBundle bundle;
  const wxImage &logo = GetAppLogoImage();
  if (!logo.IsOk()) {
    return bundle;
  }

  static constexpr std::array<int, 7> kIconSizes = {{16, 24, 32, 48, 64, 128, 256}};
  for (const int px : kIconSizes) {
    wxImage scaled = (px == logo.GetWidth() && px == logo.GetHeight())
                         ? logo
                         : logo.Scale(px, px, wxIMAGE_QUALITY_HIGH);
    if (!scaled.IsOk()) {
      continue;
    }
    wxIcon icon;
    icon.CopyFromBitmap(wxBitmap(scaled));
    if (icon.IsOk()) {
      bundle.AddIcon(icon);
    }
  }
  return bundle;
}

} // namespace IconProvider
