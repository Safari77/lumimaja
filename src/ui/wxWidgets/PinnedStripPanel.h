/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef LUMIMAJA_PINNEDSTRIPPANEL_H
#define LUMIMAJA_PINNEDSTRIPPANEL_H

#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/timer.h>

#include <vector>

#include "core/PWScore.h"
#include "os/UUID.h"

class PasswordSafeFrame;
class wxButton;

class PinnedStripPanel : public wxPanel
{
public:
  PinnedStripPanel(wxWindow *parent, PasswordSafeFrame *frame, PWScore &core);
  ~PinnedStripPanel() override;

  void Rebuild();
  void ClearAndHide();
  void RefreshThemeAndIcons();
  void UpdateTotpCodes();

private:
  struct TotpRow {
    pws_os::CUUID uuid;
    wxStaticText *codeLabel{nullptr};
  };

  void OnToggleCollapse(wxCommandEvent &evt);
  void OnTotpTimer(wxTimerEvent &evt);
  void UpdateTimerState();
  void ApplyThemeColours();

  PasswordSafeFrame *m_frame{nullptr};
  PWScore &m_core;
  bool m_collapsed{false};

  wxStaticBitmap *m_headerIcon{nullptr};
  wxStaticText *m_headerLabel{nullptr};
  wxButton *m_toggleBtn{nullptr};
  wxScrolledWindow *m_rowsContainer{nullptr};
  wxBoxSizer *m_rowsSizer{nullptr};

  std::vector<TotpRow> m_totpRows;
  wxTimer m_totpTimer;
};

#endif // LUMIMAJA_PINNEDSTRIPPANEL_H
