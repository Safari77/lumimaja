/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file pwsclip.h
 *
 * Small wrapper for Clipboard operations
 */

#ifndef _PWSCLIP_H_
#define _PWSCLIP_H_
#include <wx/timer.h>
#include "core/StringX.h"
class PWSclipboard
{
public:
  static PWSclipboard *self; //*< singleton pointer
  static PWSclipboard *GetInstance();
  static void DeleteInstance();
  bool SetData(const StringX &data);
  bool ClearData();
  void UpdateAutoClearConfig();
#if defined(__X__) || defined(__WXGTK__)
  void UsePrimarySelection(bool primary, bool clearOnChange=true);
#endif
private:
  class ClearTimer : public wxTimer
  {
  public:
    explicit ClearTimer(PWSclipboard &owner) : m_owner(owner) {}
    void Notify() override { m_owner.OnAutoClearTimer(); }
  private:
    PWSclipboard &m_owner;
  };

  PWSclipboard();
  ~PWSclipboard();
  PWSclipboard(const PWSclipboard &);
  PWSclipboard &operator=(const PWSclipboard &);
  void GenHash(const unsigned char* in, size_t inlen, unsigned char *out,
               size_t outlen);
  void OnAutoClearTimer();

  bool m_set;//<* true if we stored our data
  unsigned char m_digest[32];//*< our data hash
  wxMutex m_clipboardMutex;//*< mutex for clipboard access
  ClearTimer m_clearTimer;
};

#endif /* _PWSCLIP_H_ */

