/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include "ThemeManager.h"

#include "core/PWSprefs.h"

#include <wx/event.h>
#include <wx/grid.h>
#include <wx/settings.h>
#include <wx/toplevel.h>
#include <wx/treectrl.h>
#include <wx/window.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#ifdef __WXGTK__
#include <gio/gio.h>
#include <gtk/gtk.h>
#endif

namespace ThemeManager {

namespace {

enum class PortalScheme {
  NoPreference = 0,
  PreferDark = 1,
  PreferLight = 2,
};

struct ThemeState {
  bool initialized = false;
  bool origCaptured = false;
  std::string origThemeName;
  bool origPreferDark = false;
  PortalScheme portalScheme = PortalScheme::NoPreference;
#ifdef __WXGTK__
  GDBusConnection *bus = nullptr;
  guint portalSignalId = 0;
#endif
};

ThemeState &State()
{
  static ThemeState s;
  return s;
}

#ifdef __WXGTK__

struct GVariantDeleter {
  void operator()(GVariant *v) const noexcept
  {
    if (v != nullptr) {
      g_variant_unref(v);
    }
  }
};
using GVariantPtr = std::unique_ptr<GVariant, GVariantDeleter>;

struct GFreeDeleter {
  void operator()(gchar *p) const noexcept
  {
    g_free(p);
  }
};
using GCharPtr = std::unique_ptr<gchar, GFreeDeleter>;

bool EndsWithCaseInsensitive(const std::string &str, const char *suffix)
{
  const std::string suf(suffix);
  if (str.size() < suf.size()) {
    return false;
  }
  const size_t offset = str.size() - suf.size();
  for (size_t i = 0; i < suf.size(); ++i) {
    const auto a = static_cast<unsigned char>(str[offset + i]);
    const auto b = static_cast<unsigned char>(suf[i]);
    if (std::tolower(a) != std::tolower(b)) {
      return false;
    }
  }
  return true;
}

bool Gtk3ThemeExists(const std::string &themeName)
{
  if (themeName.empty()) {
    return false;
  }
  if (themeName == "Adwaita" || themeName == "HighContrast") {
    return true; // Built into GTK3
  }

  std::vector<std::filesystem::path> dirs;
  if (const char *home = std::getenv("HOME"); home != nullptr && *home != '\0') {
    dirs.emplace_back(std::filesystem::path(home) / ".themes");
    dirs.emplace_back(std::filesystem::path(home) / ".local" / "share" / "themes");
  }
  if (const char *xdgDataHome = std::getenv("XDG_DATA_HOME");
      xdgDataHome != nullptr && *xdgDataHome != '\0') {
    dirs.emplace_back(std::filesystem::path(xdgDataHome) / "themes");
  }
  dirs.emplace_back("/usr/local/share/themes");
  dirs.emplace_back("/usr/share/themes");

  std::error_code ec;
  for (const auto &base : dirs) {
    const auto gtk3Dir = base / themeName / "gtk-3.0";
    if (std::filesystem::is_directory(gtk3Dir, ec)) {
      return true;
    }
  }
  return false;
}

std::string ResolveLightThemeName(const std::string &origTheme)
{
  if (EndsWithCaseInsensitive(origTheme, "-dark")) {
    std::string stripped = origTheme.substr(0, origTheme.size() - 5);
    if (Gtk3ThemeExists(stripped)) {
      return stripped;
    }
    return "Adwaita";
  }
  return origTheme;
}

std::string ResolveDarkThemeName(const std::string &origTheme)
{
  if (EndsWithCaseInsensitive(origTheme, "-light")) {
    std::string stripped = origTheme.substr(0, origTheme.size() - 6);
    if (Gtk3ThemeExists(stripped)) {
      return stripped;
    }
  }
  return origTheme;
}

PortalScheme ExtractPortalColorScheme(GVariant *variant)
{
  if (variant == nullptr) {
    return PortalScheme::NoPreference;
  }

  GVariantPtr current(g_variant_ref(variant));
  for (int depth = 0; depth < 3; ++depth) {
    if (g_variant_is_of_type(current.get(), G_VARIANT_TYPE_VARIANT)) {
      current.reset(g_variant_get_variant(current.get()));
      continue;
    }
    if (g_variant_is_of_type(current.get(), G_VARIANT_TYPE_TUPLE) &&
        g_variant_n_children(current.get()) >= 1) {
      current.reset(g_variant_get_child_value(current.get(), 0));
      continue;
    }
    break;
  }

  if (current && g_variant_is_of_type(current.get(), G_VARIANT_TYPE_UINT32)) {
    const guint32 val = g_variant_get_uint32(current.get());
    if (val == 1U) {
      return PortalScheme::PreferDark;
    }
    if (val == 2U) {
      return PortalScheme::PreferLight;
    }
  }
  return PortalScheme::NoPreference;
}

void QueryPortalSchemeSync(ThemeState &st)
{
  if (st.bus == nullptr) {
    return;
  }
  GError *err = nullptr;
  GVariantPtr reply(g_dbus_connection_call_sync(
      st.bus,
      "org.freedesktop.portal.Desktop",
      "/org/freedesktop/portal/desktop",
      "org.freedesktop.portal.Settings",
      "Read",
      g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
      G_VARIANT_TYPE("(v)"),
      G_DBUS_CALL_FLAGS_NONE,
      500, // short timeout so headless/non-portal sessions never stall
      nullptr,
      &err));
  if (err != nullptr) {
    g_error_free(err);
    return;
  }
  if (reply) {
    st.portalScheme = ExtractPortalColorScheme(reply.get());
  }
}

void OnPortalSettingChanged(GDBusConnection * /*connection*/,
                            const gchar * /*sender_name*/,
                            const gchar * /*object_path*/,
                            const gchar * /*interface_name*/,
                            const gchar * /*signal_name*/,
                            GVariant *parameters,
                            gpointer /*user_data*/)
{
  if (parameters == nullptr ||
      !g_variant_is_of_type(parameters, G_VARIANT_TYPE("(ssv)"))) {
    return;
  }
  const gchar *ns = nullptr;
  const gchar *key = nullptr;
  GVariant *rawVal = nullptr;
  g_variant_get(parameters, "(&s&sv)", &ns, &key, &rawVal);
  GVariantPtr val(rawVal);

  if (ns == nullptr || key == nullptr) {
    return;
  }
  if (std::string(ns) == "org.freedesktop.appearance" &&
      std::string(key) == "color-scheme") {
    ThemeState &st = State();
    const PortalScheme next = ExtractPortalColorScheme(val.get());
    if (next != st.portalScheme) {
      st.portalScheme = next;
      const int mode = static_cast<int>(
          PWSprefs::GetInstance()->GetPref(PWSprefs::AppearanceMode));
      if (mode == PWSprefs::AppearanceSystem) {
        ApplyMode(mode);
      }
    }
  }
}

void CaptureOriginalGtkSettings(ThemeState &st)
{
  if (st.origCaptured) {
    return;
  }
  GtkSettings *settings = gtk_settings_get_default();
  if (settings == nullptr) {
    return;
  }
  gchar *rawTheme = nullptr;
  gboolean preferDark = FALSE;
  g_object_get(settings,
               "gtk-theme-name", &rawTheme,
               "gtk-application-prefer-dark-theme", &preferDark,
               nullptr);
  GCharPtr themeGuard(rawTheme);
  if (themeGuard) {
    st.origThemeName = themeGuard.get();
  }
  st.origPreferDark = (preferDark != FALSE);
  st.origCaptured = true;
}

#endif // __WXGTK__

void RefreshWidgetRecursive(wxWindow *win)
{
  if (win == nullptr) {
    return;
  }

  if (auto *grid = dynamic_cast<wxGrid *>(win); grid != nullptr) {
    grid->SetDefaultCellBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
    grid->SetDefaultCellTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT));
    grid->SetLabelBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    grid->SetLabelTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNTEXT));
    grid->SetGridLineColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNSHADOW));
    grid->ForceRefresh();
  } else if (auto *tree = dynamic_cast<wxTreeCtrl *>(win); tree != nullptr) {
    tree->SetBackgroundColour(wxNullColour);
    tree->SetForegroundColour(wxNullColour);
  }

  wxWindowList &children = win->GetChildren();
  for (wxWindow *child : children) {
    RefreshWidgetRecursive(child);
  }

  win->Refresh(true);
}

void RefreshAllTopLevelWindows()
{
  for (wxWindow *tlw : wxTopLevelWindows) {
    if (tlw == nullptr) {
      continue;
    }
    RefreshWidgetRecursive(tlw);
    wxSysColourChangedEvent evt;
    evt.SetEventObject(tlw);
    tlw->GetEventHandler()->ProcessEvent(evt);
    tlw->Update();
  }
}

} // namespace

void Initialize()
{
  ThemeState &st = State();
  if (st.initialized) {
    return;
  }
  st.initialized = true;

#ifdef __WXGTK__
  CaptureOriginalGtkSettings(st);

  GError *err = nullptr;
  st.bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (err != nullptr) {
    g_error_free(err);
    st.bus = nullptr;
  }
  if (st.bus != nullptr) {
    QueryPortalSchemeSync(st);
    st.portalSignalId = g_dbus_connection_signal_subscribe(
        st.bus,
        "org.freedesktop.portal.Desktop",
        "org.freedesktop.portal.Settings",
        "SettingChanged",
        "/org/freedesktop/portal/desktop",
        "org.freedesktop.appearance",
        G_DBUS_SIGNAL_FLAGS_NONE,
        OnPortalSettingChanged,
        nullptr,
        nullptr);
  }
#endif

  ApplyFromPrefs();
}

void Shutdown()
{
  ThemeState &st = State();
#ifdef __WXGTK__
  if (st.bus != nullptr) {
    if (st.portalSignalId != 0U) {
      g_dbus_connection_signal_unsubscribe(st.bus, st.portalSignalId);
      st.portalSignalId = 0U;
    }
    g_clear_object(&st.bus);
  }
#endif
  st.initialized = false;
}

void ApplyFromPrefs()
{
  const int mode = static_cast<int>(
      PWSprefs::GetInstance()->GetPref(PWSprefs::AppearanceMode));
  ApplyMode(mode);
}

void ApplyMode(int mode)
{
  const int clamped = std::clamp<int>(
      mode, PWSprefs::minAppearanceMode, PWSprefs::maxAppearanceMode);

#ifdef __WXGTK__
  ThemeState &st = State();
  CaptureOriginalGtkSettings(st);

  GtkSettings *settings = gtk_settings_get_default();
  if (settings != nullptr) {
    std::string targetTheme = st.origThemeName;
    bool preferDark = st.origPreferDark;

    if (clamped == PWSprefs::AppearanceDark) {
      preferDark = true;
      targetTheme = ResolveDarkThemeName(st.origThemeName);
    } else if (clamped == PWSprefs::AppearanceLight) {
      preferDark = false;
      targetTheme = ResolveLightThemeName(st.origThemeName);
    } else {
      // Automatic (System): honor XDG Desktop Portal color-scheme when set,
      // otherwise restore the original GTK3 theme and dark preference.
      if (st.portalScheme == PortalScheme::PreferDark) {
        preferDark = true;
        targetTheme = ResolveDarkThemeName(st.origThemeName);
      } else if (st.portalScheme == PortalScheme::PreferLight) {
        preferDark = false;
        targetTheme = ResolveLightThemeName(st.origThemeName);
      }
    }

    if (!targetTheme.empty()) {
      g_object_set(settings,
                   "gtk-theme-name", targetTheme.c_str(),
                   "gtk-application-prefer-dark-theme", preferDark ? TRUE : FALSE,
                   nullptr);
    } else {
      g_object_set(settings,
                   "gtk-application-prefer-dark-theme", preferDark ? TRUE : FALSE,
                   nullptr);
    }

    if (GdkScreen *screen = gdk_screen_get_default(); screen != nullptr) {
      gtk_style_context_reset_widgets(screen);
    }
  }
#else
  (void)clamped;
#endif

  RefreshAllTopLevelWindows();
}

void RefreshWindowTree(wxWindow *root)
{
  RefreshWidgetRecursive(root);
}

bool IsDarkMode()
{
  return wxSystemSettings::GetAppearance().IsDark();
}

wxColour GetErrorTextColour()
{
  return wxSystemSettings::SelectLightDark(*wxRED, wxColour(255, 110, 110));
}

wxColour GetWarningTextColour()
{
  return wxSystemSettings::SelectLightDark(wxColour(165, 42, 42),
                                           wxColour(255, 138, 128));
}

wxColour GetComparisonBackgroundColour()
{
  return wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
}

wxColour GetSubtlePanelBackgroundColour()
{
  return wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
}

} // namespace ThemeManager
