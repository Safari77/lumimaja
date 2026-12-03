/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */
// PassphraseGenDlg.h
//-----------------------------------------------------------------------------

#ifndef _PASSPHRASEGENDLG_H_
#define _PASSPHRASEGENDLG_H_

#include <wx/dialog.h>
#include <wx/spinctrl.h>
#include <wx/choice.h>
#include <wx/checkbox.h>
#include <wx/textctrl.h>
#include <wx/stattext.h>

#include "core/PassphraseGen.h"

class PassphraseGenDlg : public wxDialog
{
public:
  explicit PassphraseGenDlg(wxWindow *parent);

  const StringX &GetPassphrase() const noexcept { return m_passphrase; }

private:
  void Regenerate();
  PWSPassphrase::Options CurrentOptions() const;

  void OnOptionChanged(wxCommandEvent &evt);
  void OnWordCountChanged(wxSpinEvent &evt);
  void OnRegenerate(wxCommandEvent &evt);

  wxTextCtrl *m_previewCtrl{nullptr};
  wxStaticText *m_entropyLabel{nullptr};
  wxChoice *m_wordlistChoice{nullptr};
  wxSpinCtrl *m_wordCountSpin{nullptr};
  wxChoice *m_separatorChoice{nullptr};
  wxCheckBox *m_capitalizeCB{nullptr};
  wxCheckBox *m_appendDigitCB{nullptr};
  StringX m_passphrase;
};

#endif /* _PASSPHRASEGENDLG_H_ */
