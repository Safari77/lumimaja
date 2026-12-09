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
#include "ThemeManager.h"
#include "core/PWSprefs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

#include <wx/bitmap.h>
#include <wx/colour.h>
#include <wx/icon.h>
#include <wx/mstream.h>
#include <wx/settings.h>

namespace {

#include "icon_svg_catalog.inc"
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

std::string ColourToHex(const wxColour &c) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), "#%02X%02X%02X",
                static_cast<unsigned>(c.Red()),
                static_cast<unsigned>(c.Green()),
                static_cast<unsigned>(c.Blue()));
  return std::string(buf);
}

wxColour BlendColours(const wxColour &fg, const wxColour &bg, double fgWeight) {
  const auto blendChannel = [fgWeight](unsigned char a, unsigned char b) -> unsigned char {
    const double v = static_cast<double>(a) * fgWeight + static_cast<double>(b) * (1.0 - fgWeight);
    return static_cast<unsigned char>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
  };
  return wxColour(blendChannel(fg.Red(), bg.Red()),
                  blendChannel(fg.Green(), bg.Green()),
                  blendChannel(fg.Blue(), bg.Blue()));
}

void ReplaceAll(std::string &text, std::string_view token, std::string_view value) {
  if (token.empty()) {
    return;
  }
  size_t pos = 0;
  while ((pos = text.find(token, pos)) != std::string::npos) {
    text.replace(pos, token.size(), value);
    pos += value.size();
  }
}

std::string_view LookupSvgTemplate(IconProvider::IconId id) {
  using IconProvider::IconId;
  switch (id) {
    case IconId::FileNew:               return kSvg_file_plus;
    case IconId::FileOpen:              return kSvg_folder_open;
    case IconId::FileClose:             return kSvg_folder_x;
    case IconId::FileSave:              return kSvg_save;
    case IconId::CopyPassword:          return kSvg_key_round;
    case IconId::CopyUser:              return kSvg_user;
    case IconId::CopyNotes:             return kSvg_sticky_note;
    case IconId::ClearClipboard:        return kSvg_clipboard_x;
    case IconId::Autotype:              return kSvg_keyboard;
    case IconId::BrowseUrl:             return kSvg_globe;
    case IconId::BrowseUrlPlus:         return kSvg_globe_play;
    case IconId::SendEmail:             return kSvg_mail;
    case IconId::EntryAdd:              return kSvg_plus_circle;
    case IconId::NoteAdd:               return kSvg_note_plus;
    case IconId::Pin:                   return kSvg_pin;
    case IconId::EntryEdit:             return kSvg_pencil;
    case IconId::EntryDelete:           return kSvg_trash;
    case IconId::ExpandAll:             return kSvg_chevrons_down;
    case IconId::CollapseAll:           return kSvg_chevrons_up;
    case IconId::Options:               return kSvg_settings;
    case IconId::Help:                  return kSvg_help_circle;
    case IconId::DragGroup:             return kSvg_folder;
    case IconId::DragTitle:             return kSvg_type;
    case IconId::FindClose:             return kSvg_x;
    case IconId::FindNext:              return kSvg_search;
    case IconId::FindCaseSensitive:     return kSvg_case_sensitive;
    case IconId::FindAdvanced:          return kSvg_sliders_horizontal;
    case IconId::FindReport:            return kSvg_file_text;
    case IconId::FindClear:             return kSvg_eraser;
    case IconId::TreeFolder:            return kSvg_tree_folder;
    case IconId::TreePinned:            return kSvg_tree_pinned;
    case IconId::TreeNote:              return kSvg_tree_note;
    case IconId::TreeEntry:             return kSvg_tree_entry;
    case IconId::TreeEntryWarn:         return kSvg_tree_entry_warn;
    case IconId::TreeEntryExpired:      return kSvg_tree_entry_exp;
    case IconId::TreeAlias:             return kSvg_tree_alias;
    case IconId::TreeAliasBase:         return kSvg_tree_abase;
    case IconId::TreeAliasBaseWarn:     return kSvg_tree_abase_warn;
    case IconId::TreeAliasBaseExpired:  return kSvg_tree_abase_exp;
    case IconId::TreeShortcut:          return kSvg_tree_shortcut;
    case IconId::TreeShortcutBase:      return kSvg_tree_sbase;
    case IconId::TreeShortcutBaseWarn:  return kSvg_tree_sbase_warn;
    case IconId::TreeShortcutBaseExpired: return kSvg_tree_sbase_exp;
    case IconId::TreeAttachmentText:    return kSvg_tree_att_text;
    case IconId::TreeAttachmentBinary:  return kSvg_tree_att_binary;
    case IconId::Lock:                  return kSvg_lock;
    case IconId::Unlock:                return kSvg_unlock;
    case IconId::About:                 return kSvg_info;
    case IconId::Exit:                  return kSvg_log_out;
    case IconId::TrayLocked:            return kSvg_tray_locked;
    case IconId::TrayUnlocked:          return kSvg_tray_unlocked;
    case IconId::TrayClosedBlack:
    case IconId::TrayClosedBlue:
    case IconId::TrayClosedYellow:
    case IconId::TrayClosedWhite:       return kSvg_tray_closed;
    case IconId::YubiKey:               return kSvg_yubikey;
    case IconId::VirtualKeyboard:       return kSvg_keyboard;
  }
  return {};
}

std::string GetFgHex(IconProvider::IconTone tone) {
  const wxColour textColour = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
  const wxColour bgColour = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
  const wxColour fgColour = (tone == IconProvider::IconTone::Disabled)
                                ? BlendColours(textColour, bgColour, 0.36)
                                : textColour;
  return ColourToHex(fgColour);
}

std::string_view ExtractSvgBody(std::string_view svg) {
  const size_t openEnd = svg.find('>');
  const size_t closeStart = svg.rfind("</svg>");
  if (openEnd == std::string_view::npos || closeStart == std::string_view::npos ||
      closeStart <= openEnd) {
    return {};
  }
  return svg.substr(openEnd + 1, closeStart - openEnd - 1);
}

std::string RenderThemedSvg(IconProvider::IconId id, IconProvider::IconTone tone) {
  const std::string_view tmpl = LookupSvgTemplate(id);
  if (tmpl.empty()) {
    return {};
  }

  std::string svg(tmpl);

  const bool dark = ThemeManager::IsDarkMode();
  const std::string fgHex = GetFgHex(tone);

  ReplaceAll(svg, "currentColor", fgHex);

  if (tone == IconProvider::IconTone::Disabled) {
    ReplaceAll(svg, "#FOLDER#", fgHex);
    ReplaceAll(svg, "#INFO#", fgHex);
    ReplaceAll(svg, "#OK#", fgHex);
    ReplaceAll(svg, "#WARN#", fgHex);
    ReplaceAll(svg, "#DANGER#", fgHex);
    ReplaceAll(svg, "#SHORTCUT#", fgHex);
    ReplaceAll(svg, "#YUBI#", fgHex);
    ReplaceAll(svg, "#ATT_TEXT#", fgHex);
    ReplaceAll(svg, "#ATT_BIN#", fgHex);
  } else {
    ReplaceAll(svg, "#FOLDER#", dark ? "#FBBF24" : "#D97706");
    ReplaceAll(svg, "#INFO#", dark ? "#60A5FA" : "#2563EB");
    ReplaceAll(svg, "#OK#", dark ? "#4ADE80" : "#16A34A");
    ReplaceAll(svg, "#WARN#", dark ? "#FBBF24" : "#D97706");
    ReplaceAll(svg, "#DANGER#", dark ? "#F87171" : "#DC2626");
    ReplaceAll(svg, "#SHORTCUT#", dark ? "#2DD4BF" : "#0D9488");
    ReplaceAll(svg, "#YUBI#", dark ? "#4ADE80" : "#15803D");
    ReplaceAll(svg, "#ATT_TEXT#", dark ? "#2DD4BF" : "#0D9488");
    ReplaceAll(svg, "#ATT_BIN#", dark ? "#C084FC" : "#7C3AED");
  }

  switch (id) {
    case IconProvider::IconId::TrayClosedBlack:
      ReplaceAll(svg, "#TRAY_FILL#", "#1F2937");
      ReplaceAll(svg, "#TRAY_STROKE#", "#9CA3AF");
      ReplaceAll(svg, "#TRAY_INNER#", "#F9FAFB");
      break;
    case IconProvider::IconId::TrayClosedBlue:
      ReplaceAll(svg, "#TRAY_FILL#", "#2563EB");
      ReplaceAll(svg, "#TRAY_STROKE#", "#1E3A8A");
      ReplaceAll(svg, "#TRAY_INNER#", "#FFFFFF");
      break;
    case IconProvider::IconId::TrayClosedYellow:
      ReplaceAll(svg, "#TRAY_FILL#", "#EAB308");
      ReplaceAll(svg, "#TRAY_STROKE#", "#854D0E");
      ReplaceAll(svg, "#TRAY_INNER#", "#1F2937");
      break;
    case IconProvider::IconId::TrayClosedWhite:
      ReplaceAll(svg, "#TRAY_FILL#", "#F8FAFC");
      ReplaceAll(svg, "#TRAY_STROKE#", "#475569");
      ReplaceAll(svg, "#TRAY_INNER#", "#1E293B");
      break;
    default:
      break;
  }

  return svg;
}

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

int GetIconScalePercent() {
  const int raw = static_cast<int>(
      PWSprefs::GetInstance()->GetPref(PWSprefs::IconScale));
  return std::clamp<int>(raw, PWSprefs::minIconScale, PWSprefs::maxIconScale);
}

int GetScaledPx(int basePx) {
  if (basePx <= 0) {
    return 0;
  }
  const double scaled =
      static_cast<double>(basePx) * static_cast<double>(GetIconScalePercent()) / 100.0;
  return std::max(1, static_cast<int>(std::lround(scaled)));
}

wxSize GetScaledSize(const wxSize &baseSize) {
  return wxSize(GetScaledPx(baseSize.x), GetScaledPx(baseSize.y));
}

wxSize GetScaledSize(int basePx) {
  const int px = GetScaledPx(basePx);
  return wxSize(px, px);
}

wxBitmapBundle GetIcon(IconId id, const wxSize &baseLogicalSize, IconTone tone) {
  const wxSize scaledSize = GetScaledSize(baseLogicalSize);
  if (scaledSize.x <= 0 || scaledSize.y <= 0) {
    return wxBitmapBundle();
  }
#ifdef wxHAS_SVG
  const std::string svg = RenderThemedSvg(id, tone);
  if (svg.empty()) {
    return wxBitmapBundle();
  }
  return wxBitmapBundle::FromSVG(svg.c_str(), scaledSize);
#else
  (void)id;
  (void)tone;
  return wxBitmapBundle();
#endif
}

wxBitmapBundle GetIcon(IconId id, int baseLogicalPx, IconTone tone) {
  return GetIcon(id, wxSize(baseLogicalPx, baseLogicalPx), tone);
}

wxBitmapBundle GetCompositeIcon(const std::vector<IconId> &ids,
                                int baseLogicalPx, IconTone tone) {
  if (ids.empty()) {
    return wxBitmapBundle();
  }
  if (ids.size() == 1) {
    return GetIcon(ids[0], baseLogicalPx, tone);
  }
  const int scaledH = GetScaledPx(baseLogicalPx);
  if (scaledH <= 0) {
    return wxBitmapBundle();
  }
#ifdef wxHAS_SVG
  constexpr int kCellUnits = 24;
  constexpr int kGapUnits = 2;
  const int count = static_cast<int>(ids.size());
  const int totalUnits = count * kCellUnits + (count - 1) * kGapUnits;
  const int scaledW = std::max(
      1, static_cast<int>(std::lround(
             static_cast<double>(scaledH) * static_cast<double>(totalUnits) /
             static_cast<double>(kCellUnits))));

  const std::string fgHex = GetFgHex(tone);
  std::string composed;
  composed.reserve(ids.size() * 320 + 160);
  composed += "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"";
  composed += std::to_string(totalUnits);
  composed += "\" height=\"24\" viewBox=\"0 0 ";
  composed += std::to_string(totalUnits);
  composed += " 24\" fill=\"none\" stroke=\"";
  composed += fgHex;
  composed += "\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">";

  for (size_t i = 0; i < ids.size(); ++i) {
    const std::string rendered = RenderThemedSvg(ids[i], tone);
    const std::string_view body = ExtractSvgBody(rendered);
    if (body.empty()) {
      continue;
    }
    const int offset = static_cast<int>(i) * (kCellUnits + kGapUnits);
    composed += "<g transform=\"translate(";
    composed += std::to_string(offset);
    composed += ",0)\">";
    composed.append(body.data(), body.size());
    composed += "</g>";
  }
  composed += "</svg>";
  return wxBitmapBundle::FromSVG(composed.c_str(), wxSize(scaledW, scaledH));
#else
  (void)tone;
  return wxBitmapBundle();
#endif
}

} // namespace IconProvider
